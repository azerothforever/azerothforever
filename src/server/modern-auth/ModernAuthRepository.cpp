/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernAuthRepository.h"
#include "../shared/Network/ModernCharacterText.h"
#include "../shared/Realms/ForeverClientBuild.h"
#include "ModernCharacterRosterRepository.h"
#include <array>
#include <cmath>
#include <mutex>
#include <mysql.h>
#include <openssl/crypto.h>
#include <stdexcept>
#include <string_view>

namespace Forever::Bnet
{
namespace
{
class MysqlError : public std::runtime_error
{
public:
    explicit MysqlError(unsigned code) : std::runtime_error("Modern auth database operation failed (" + std::to_string(code) + ')'), Code(code) { }
    unsigned const Code;
};

// Calls may originate on different worker threads; each invocation is serialized on the connection.
class ThreadScope
{
public:
    ThreadScope()
    {
        if (mysql_thread_init())
            throw std::runtime_error("Modern auth database thread initialization failed");
    }
    ~ThreadScope() { mysql_thread_end(); }
};

using Connection = std::unique_ptr<MYSQL, decltype(&mysql_close)>;
using Stmt = std::unique_ptr<MYSQL_STMT, decltype(&mysql_stmt_close)>;

void RequireOption(MYSQL* db, mysql_option option, void const* value)
{
    if (mysql_options(db, option, value))
        throw MysqlError(mysql_errno(db));
}

Connection OpenSecureConnection(ModernDbOptions const& options)
{
    if (options.User.empty() || options.Database.empty())
        throw std::invalid_argument("Invalid modern database options");

    ThreadScope thread;
    Connection db(mysql_init(nullptr), mysql_close);
    if (!db)
        throw std::runtime_error("MySQL connection initialization failed");
    unsigned timeout = 5;
    RequireOption(db.get(), MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
    RequireOption(db.get(), MYSQL_OPT_READ_TIMEOUT, &timeout);
    RequireOption(db.get(), MYSQL_OPT_WRITE_TIMEOUT, &timeout);
    unsigned protocol = MYSQL_PROTOCOL_TCP;
    if (!options.SharedMemoryName.empty())
    {
#ifdef _WIN32
        if (options.Host != "localhost")
            throw std::invalid_argument("MySQL shared memory must be local");
        protocol = MYSQL_PROTOCOL_MEMORY;
        RequireOption(db.get(), MYSQL_SHARED_MEMORY_BASE_NAME, options.SharedMemoryName.c_str());
#else
        throw std::invalid_argument("MySQL shared memory is Windows-only");
#endif
    }
    else
    {
        if (options.Host.empty() || options.CertificateAuthority.empty() || !options.Port)
            throw std::invalid_argument("MySQL TCP requires an explicit trusted CA and server identity");
        mysql_ssl_mode mode = SSL_MODE_VERIFY_IDENTITY;
        RequireOption(db.get(), MYSQL_OPT_SSL_CA, options.CertificateAuthority.c_str());
        RequireOption(db.get(), MYSQL_OPT_SSL_MODE, &mode);
    }
    RequireOption(db.get(), MYSQL_OPT_PROTOCOL, &protocol);
    if (!mysql_real_connect(db.get(), options.Host.c_str(), options.User.c_str(), options.Password.c_str(),
        options.Database.c_str(), options.Port, nullptr, 0))
        throw MysqlError(mysql_errno(db.get()));
    if (mysql_set_character_set(db.get(), "utf8mb4"))
        throw MysqlError(mysql_errno(db.get()));
    return db;
}

void CloseSecureConnection(Connection& db) noexcept
{
    // Close in an initialized client thread; the owning library outlives the repository.
    if (db && !mysql_thread_init())
    {
        db.reset();
        mysql_thread_end();
    }
}

class Statement
{
public:
    Statement(MYSQL* db, std::string_view sql) : _stmt(mysql_stmt_init(db), mysql_stmt_close)
    {
        if (!_stmt)
            throw MysqlError(mysql_errno(db));
        Check(mysql_stmt_prepare(_stmt.get(), sql.data(), static_cast<unsigned long>(sql.size())));
    }
    template <std::size_t N>
    void Execute(std::array<MYSQL_BIND, N>& params)
    {
        if (mysql_stmt_param_count(_stmt.get()) != N)
            throw std::runtime_error("Modern auth statement parameter mismatch");
        if constexpr (N != 0)
            Check(mysql_stmt_bind_param(_stmt.get(), params.data()));
        Check(mysql_stmt_execute(_stmt.get()));
    }
    template <std::size_t N>
    std::uint64_t Result(std::array<MYSQL_BIND, N>& columns)
    {
        if (mysql_stmt_field_count(_stmt.get()) != N)
            throw std::runtime_error("Modern auth statement result mismatch");
        Check(mysql_stmt_bind_result(_stmt.get(), columns.data()));
        Check(mysql_stmt_store_result(_stmt.get()));
        return mysql_stmt_num_rows(_stmt.get());
    }
    bool Next()
    {
        int status = mysql_stmt_fetch(_stmt.get());
        if (status == MYSQL_NO_DATA)
            return false;
        Check(status);
        return true;
    }
    std::uint64_t Affected() const
    {
        auto rows = mysql_stmt_affected_rows(_stmt.get());
        if (rows == static_cast<my_ulonglong>(-1))
            throw MysqlError(mysql_stmt_errno(_stmt.get()));
        return rows;
    }

private:
    void Check(int result) const
    {
        if (result)
            throw MysqlError(mysql_stmt_errno(_stmt.get()));
    }
    Stmt _stmt;
};

MYSQL_BIND Number(std::uint64_t& value)
{
    MYSQL_BIND bind{};
    bind.buffer_type = MYSQL_TYPE_LONGLONG;
    bind.buffer = &value;
    bind.is_unsigned = true;
    return bind;
}
MYSQL_BIND Number(std::uint32_t& value)
{
    MYSQL_BIND bind{};
    bind.buffer_type = MYSQL_TYPE_LONG;
    bind.buffer = &value;
    bind.is_unsigned = true;
    return bind;
}
MYSQL_BIND Number(std::uint8_t& value)
{
    MYSQL_BIND bind{};
    bind.buffer_type = MYSQL_TYPE_TINY;
    bind.buffer = &value;
    bind.is_unsigned = true;
    return bind;
}
MYSQL_BIND Number(std::int32_t& value)
{
    MYSQL_BIND bind{};
    bind.buffer_type = MYSQL_TYPE_LONG;
    bind.buffer = &value;
    return bind;
}
MYSQL_BIND Number(float& value)
{
    MYSQL_BIND bind{};
    bind.buffer_type = MYSQL_TYPE_FLOAT;
    bind.buffer = &value;
    return bind;
}
MYSQL_BIND Text(std::string_view text, unsigned long& length)
{
    MYSQL_BIND bind{};
    length = static_cast<unsigned long>(text.size());
    bind.buffer_type = MYSQL_TYPE_STRING;
    bind.buffer = const_cast<char*>(text.data());
    bind.buffer_length = length;
    bind.length = &length;
    return bind;
}

template <std::size_t Size>
MYSQL_BIND Binary(std::array<std::uint8_t, Size>& bytes, unsigned long& length)
{
    MYSQL_BIND bind{};
    length = static_cast<unsigned long>(Size);
    bind.buffer_type = MYSQL_TYPE_BLOB;
    bind.buffer = bytes.data();
    bind.buffer_length = length;
    bind.length = &length;
    return bind;
}

template <std::size_t Size>
MYSQL_BIND OutputText(std::array<char, Size>& bytes, unsigned long& length)
{
    MYSQL_BIND bind{};
    bind.buffer_type = MYSQL_TYPE_STRING;
    bind.buffer = bytes.data();
    bind.buffer_length = static_cast<unsigned long>(Size);
    bind.length = &length;
    return bind;
}

constexpr std::size_t MaxRosterRows = 64;
constexpr std::string_view RosterListSql =
    "SELECT guid,name,race,character_class,sex,level,slot_position FROM forever_character_roster "
    "WHERE bnet_account_id=? AND game_account_id=? AND realm_address=? AND game_region=? "
    "ORDER BY slot_position,guid LIMIT 65";

constexpr std::string_view CharacterLocationSql =
    "SELECT l.guid,l.client_build,l.map_id,l.position_x,l.position_y,l.position_z,l.orientation,l.revision "
    "FROM forever_character_roster r JOIN forever_character_location l ON l.realm_address=r.realm_address "
    "AND l.guid=r.guid AND l.bnet_account_id=r.bnet_account_id AND l.game_account_id=r.game_account_id "
    "AND l.game_region=r.game_region WHERE r.bnet_account_id=? AND r.game_account_id=? "
    "AND r.realm_address=? AND r.game_region=? AND r.guid=? AND l.client_build=? LIMIT 2";

constexpr std::string_view TicketPrefix = "TC-";

constexpr std::string_view WorldGrantPrefix = "WG-";
constexpr std::string_view WorldGrantJoins =
    " JOIN forever_bnet_game_account g ON g.game_account_id=w.game_account_id AND g.bnet_account_id=w.bnet_account_id AND g.region=w.game_region "
    "JOIN forever_bnet_account b ON b.id=g.bnet_account_id JOIN account a ON a.id=g.game_account_id "
    "JOIN forever_bnet_realm r ON r.realm_address=w.realm_address AND r.game_region=g.region AND r.client_build=w.client_build ";
constexpr std::string_view WorldGrantEligible =
    " AND b.enabled=1 AND a.locked=0 AND a.lock_country IN ('00','') "
    "AND NOT EXISTS (SELECT 1 FROM account_banned ban WHERE ban.id=a.id AND ban.active=1 "
    "AND (ban.unbandate=ban.bandate OR ban.unbandate>UNIX_TIMESTAMP())) ";
constexpr std::string_view WorldGrantLive =
    " AND w.consumed_at IS NULL AND w.revoked_at IS NULL AND w.expires_at>UTC_TIMESTAMP(6) ";

std::string WorldGrantIssueSql()
{
    return std::string("INSERT INTO forever_world_join_grant(digest,bnet_account_id,game_account_id,realm_address,game_region,"
        "client_build,platform_type,client_arch,client_type,issued_at,expires_at) "
        "SELECT ?,b.id,g.game_account_id,r.realm_address,g.region,r.client_build,?,?,?,UTC_TIMESTAMP(6),"
        "UTC_TIMESTAMP(6)+INTERVAL 30 SECOND FROM forever_bnet_game_account g "
        "JOIN forever_bnet_account b ON b.id=g.bnet_account_id JOIN account a ON a.id=g.game_account_id "
        "JOIN forever_bnet_realm r ON r.realm_address=? AND r.game_region=g.region "
        "WHERE b.id=? AND g.game_account_id=? AND g.region=? AND r.client_build=?") + std::string(WorldGrantEligible);
}

std::string WorldGrantLookupSql()
{
    return std::string("SELECT w.bnet_account_id,w.game_account_id,w.realm_address,w.game_region,w.client_build,"
        "w.platform_type,w.client_arch,w.client_type FROM forever_world_join_grant w") +
        std::string(WorldGrantJoins) + "WHERE w.digest=?" + std::string(WorldGrantLive) + std::string(WorldGrantEligible);
}

std::string WorldGrantConsumeSql()
{
    return std::string("UPDATE forever_world_join_grant w") + std::string(WorldGrantJoins) +
        "SET w.consumed_at=UTC_TIMESTAMP(6) WHERE w.digest=? AND w.bnet_account_id=? AND w.game_account_id=? "
        "AND w.realm_address=? AND w.game_region=? AND w.client_build=? AND w.platform_type=? "
        "AND w.client_arch=? AND w.client_type=?" + std::string(WorldGrantLive) + std::string(WorldGrantEligible);
}

}

ModernMysqlLibrary::ModernMysqlLibrary()
{
    if (mysql_library_init(0, nullptr, nullptr))
        throw std::runtime_error("MySQL client library initialization failed");
}
ModernMysqlLibrary::~ModernMysqlLibrary() { mysql_library_end(); }

class ModernAuthRepository::Impl
{
public:
    Impl(ModernDbOptions const& options, std::chrono::seconds lifetime) : Db(nullptr, mysql_close), Lifetime(lifetime)
    {
        if (options.User.empty() || options.Database.empty() || lifetime <= std::chrono::seconds::zero() ||
            lifetime > std::chrono::hours(1))
            throw std::invalid_argument("Invalid modern auth database options");
        Db = OpenSecureConnection(options);
    }
    ~Impl()
    {
        CloseSecureConnection(Db);
    }
    void Execute(char const* sql)
    {
        if (mysql_query(Db.get(), sql))
            throw MysqlError(mysql_errno(Db.get()));
    }
    std::optional<AccountId> TicketAccount(Detail::TokenDigest& digest, bool consumed)
    {
        Statement stmt(Db.get(), consumed ?
            "SELECT bnet_account_id FROM forever_bnet_login_ticket WHERE digest=? AND consumed_at IS NOT NULL" :
            "SELECT t.bnet_account_id FROM forever_bnet_login_ticket t JOIN forever_bnet_account a ON a.id=t.bnet_account_id "
            "WHERE t.digest=? AND t.consumed_at IS NULL AND t.revoked_at IS NULL AND t.expires_at>UTC_TIMESTAMP(6) AND a.enabled=1");
        unsigned long length = 0;
        std::array params{ Binary(digest, length) };
        stmt.Execute(params);
        AccountId id = 0;
        std::array columns{ Number(id) };
        auto rows = stmt.Result(columns);
        if (!rows)
            return {};
        if (rows != 1 || !stmt.Next() || !id)
            throw std::runtime_error("Invalid modern ticket result");
        return id;
    }
    Connection Db;
    std::chrono::seconds Lifetime;
    std::mutex Mutex;
};

ModernAuthRepository::ModernAuthRepository(ModernDbOptions const& options, std::chrono::seconds lifetime)
    : _impl(std::make_unique<Impl>(options, lifetime)) { }
ModernAuthRepository::~ModernAuthRepository() = default;

void ModernAuthRepository::ValidateSchema()
{
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    for (std::string_view query : {
        "SELECT id,login,srp_version,srp_salt,srp_verifier,enabled FROM forever_bnet_account LIMIT 0",
        "SELECT g.game_account_id,g.display_name,g.region,b.enabled,a.expansion,a.locked,a.lock_country,"
            "ban.active,ban.bandate,ban.unbandate FROM forever_bnet_game_account g "
            "JOIN forever_bnet_account b ON b.id=g.bnet_account_id JOIN account a ON a.id=g.game_account_id "
            "LEFT JOIN account_banned ban ON ban.id=a.id LIMIT 0",
        "SELECT digest,bnet_account_id,issued_at,expires_at,consumed_at,revoked_at FROM forever_bnet_login_ticket LIMIT 0",
        "SELECT game_region,realm_address,client_build,name,cfg_timezone,cfg_category,cfg_rules,cfg_language,"
            "content_set,super_district FROM forever_bnet_realm LIMIT 0",
        "INSERT INTO forever_bnet_login_ticket(digest,bnet_account_id,issued_at,expires_at) VALUES(?,?,?,?)",
        "UPDATE forever_bnet_login_ticket SET consumed_at=?,revoked_at=? WHERE digest=?",
        "DELETE FROM forever_bnet_login_ticket WHERE expires_at<=UTC_TIMESTAMP(6) LIMIT 1000" })
    {
        Statement probe(_impl->Db.get(), query); // Prepare only; no modifications or account access.
    }
}

std::vector<ModernRealmInfo> ModernAuthRepository::LoadRealmCatalog()
{
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(),
        "SELECT game_region,realm_address,client_build,name,cfg_timezone,cfg_category,cfg_rules,cfg_language,"
        "content_set,super_district FROM forever_bnet_realm ORDER BY realm_address LIMIT 129");
    std::array<MYSQL_BIND, 0> params{};
    stmt.Execute(params);
    ModernRealmInfo row{};
    std::array<char, 129> name{};
    unsigned long nameLength = 0;
    std::array columns{ Number(row.GameRegion), Number(row.Address), Number(row.Build), OutputText(name, nameLength),
        Number(row.ConfigTimezone), Number(row.ConfigCategory), Number(row.ConfigRules), Number(row.ConfigLanguage),
        Number(row.ContentSet), Number(row.SuperDistrict) };
    auto rows = stmt.Result(columns);
    if (rows > 128)
        throw std::runtime_error("Modern realm metadata exceeds bound");
    std::vector<ModernRealmInfo> result;
    result.reserve(static_cast<std::size_t>(rows));
    while (stmt.Next())
    {
        if (!nameLength || nameLength > 128)
            throw std::runtime_error("Invalid realm metadata name");
        row.Name.assign(name.data(), nameLength);
        result.push_back(row);
    }
    if (result.size() != rows)
        throw std::runtime_error("Incomplete realm metadata result");
    return result;
}

void ModernAuthRepository::ValidateWorldGrantSchema()
{
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    for (auto const& query : {WorldGrantIssueSql(), WorldGrantLookupSql(), WorldGrantConsumeSql(),
        std::string("UPDATE forever_world_join_grant SET revoked_at=UTC_TIMESTAMP(6) WHERE digest=? AND consumed_at IS NULL AND revoked_at IS NULL"),
        std::string("DELETE FROM forever_world_join_grant WHERE expires_at<=UTC_TIMESTAMP(6) LIMIT 1000")})
    {
        Statement probe(_impl->Db.get(), query); // Prepare only.
    }
}

std::optional<std::string> ModernAuthRepository::IssueWorldGrant(WorldGrantBinding binding)
{
    if (!World::ValidWorldIdentity(binding))
        return {};
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    _impl->Execute("DELETE FROM forever_world_join_grant WHERE expires_at<=UTC_TIMESTAMP(6) LIMIT 1000");
    for (unsigned attempt = 0; attempt < 3; ++attempt)
    {
        auto token = Detail::MakeToken(WorldGrantPrefix);
        auto digest = Detail::DigestToken(token, WorldGrantPrefix);
        if (!digest)
            return {};
        try
        {
            Statement stmt(_impl->Db.get(), WorldGrantIssueSql());
            unsigned long length = 0;
            std::array params{Binary(*digest, length), Number(binding.PlatformType), Number(binding.ClientArch),
                Number(binding.ClientType), Number(binding.RealmAddress), Number(binding.BnetAccount),
                Number(binding.GameAccount), Number(binding.GameRegion), Number(binding.Build)};
            stmt.Execute(params);
            if (stmt.Affected() == 1)
                return token;
            OPENSSL_cleanse(token.data(), token.size());
            return {};
        }
        catch (MysqlError const& error)
        {
            OPENSSL_cleanse(token.data(), token.size());
            if (error.Code != 1062)
                throw;
        }
    }
    return {};
}

std::optional<WorldGrantBinding> ModernAuthRepository::LookupWorldGrant(std::string_view token)
{
    auto digest = Detail::DigestToken(token, WorldGrantPrefix);
    if (!digest)
        return {};
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), WorldGrantLookupSql());
    unsigned long length = 0;
    std::array params{Binary(*digest, length)};
    stmt.Execute(params);
    WorldGrantBinding binding{};
    std::array columns{Number(binding.BnetAccount), Number(binding.GameAccount), Number(binding.RealmAddress),
        Number(binding.GameRegion), Number(binding.Build), Number(binding.PlatformType),
        Number(binding.ClientArch), Number(binding.ClientType)};
    auto rows = stmt.Result(columns);
    if (!rows)
        return {};
    if (rows != 1 || !stmt.Next() || !World::ValidWorldIdentity(binding))
        throw std::runtime_error("Invalid World grant result");
    return binding;
}

bool ModernAuthRepository::ConsumeWorldGrant(std::string_view token, WorldGrantBinding expected)
{
    auto digest = Detail::DigestToken(token, WorldGrantPrefix);
    if (!digest || !World::ValidWorldIdentity(expected))
        return false;
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), WorldGrantConsumeSql());
    unsigned long length = 0;
    std::array params{Binary(*digest, length), Number(expected.BnetAccount), Number(expected.GameAccount),
        Number(expected.RealmAddress), Number(expected.GameRegion), Number(expected.Build),
        Number(expected.PlatformType), Number(expected.ClientArch), Number(expected.ClientType)};
    // One atomic conditional UPDATE. Never retry a possibly committed redemption.
    stmt.Execute(params);
    return stmt.Affected() == 1;
}

bool ModernAuthRepository::RevokeWorldGrant(std::string_view token)
{
    auto digest = Detail::DigestToken(token, WorldGrantPrefix);
    if (!digest)
        return false;
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), "UPDATE forever_world_join_grant SET revoked_at=UTC_TIMESTAMP(6) "
        "WHERE digest=? AND consumed_at IS NULL AND revoked_at IS NULL");
    unsigned long length = 0;
    std::array params{Binary(*digest, length)};
    stmt.Execute(params);
    return stmt.Affected() == 1;
}

std::optional<LocalAccount> ModernAuthRepository::AccountByLogin(std::string_view login)
{
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), "SELECT id,login,srp_salt,srp_verifier,enabled FROM forever_bnet_account WHERE login=? AND srp_version=2");
    unsigned long inputLength = 0;
    std::array params{ Text(login, inputLength) };
    stmt.Execute(params);
    LocalAccount account{};
    std::array<char, 70> name{};
    unsigned long nameLength = 0, saltLength = 0, verifierLength = 0;
    std::uint8_t enabled = 0;
    std::array columns{ Number(account.Id), OutputText(name, nameLength), Binary(account.Credentials.PasswordSalt, saltLength),
        Binary(account.Credentials.PasswordVerifier, verifierLength), Number(enabled) };
    auto rows = stmt.Result(columns);
    if (!rows)
        return {};
    if (rows != 1 || !stmt.Next() || !account.Id || !nameLength || nameLength > name.size() ||
        saltLength != account.Credentials.PasswordSalt.size() || verifierLength != account.Credentials.PasswordVerifier.size())
        throw std::runtime_error("Invalid modern account record");
    account.Login.assign(name.data(), nameLength);
    account.Enabled = enabled == 1;
    return account;
}

bool ModernAuthRepository::AccountActive(AccountId id)
{
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), "SELECT enabled FROM forever_bnet_account WHERE id=? AND srp_version=2");
    std::array params{ Number(id) };
    stmt.Execute(params);
    std::uint8_t enabled = 0;
    std::array columns{ Number(enabled) };
    return stmt.Result(columns) == 1 && stmt.Next() && enabled == 1;
}

std::vector<DatabaseGameAccount> ModernAuthRepository::GameAccounts(AccountId id)
{
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), "SELECT g.game_account_id,g.display_name,a.expansion,g.region "
        "FROM forever_bnet_game_account g JOIN forever_bnet_account b ON b.id=g.bnet_account_id "
        "JOIN account a ON a.id=g.game_account_id WHERE g.bnet_account_id=? AND b.enabled=1 AND a.locked=0 "
        "AND a.lock_country IN ('00','') AND NOT EXISTS (SELECT 1 FROM account_banned ban WHERE ban.id=a.id "
        "AND ban.active=1 AND (ban.unbandate=ban.bandate OR ban.unbandate>UNIX_TIMESTAMP())) "
        "ORDER BY g.game_account_id LIMIT 65");
    std::array params{ Number(id) };
    stmt.Execute(params);
    std::uint32_t game = 0;
    std::uint8_t expansion = 0, region = 0;
    std::array<char, 512> name{};
    unsigned long length = 0;
    std::array columns{ Number(game), OutputText(name, length), Number(expansion), Number(region) };
    auto rows = stmt.Result(columns);
    if (rows > 64)
        throw std::runtime_error("Modern game account mapping exceeds bound");
    std::vector<DatabaseGameAccount> result;
    while (stmt.Next())
    {
        if (!game || !region || !length || length > 128)
            throw std::runtime_error("Invalid modern game account mapping");
        result.push_back({ game, { name.data(), length }, expansion, region });
    }
    return result;
}

std::optional<std::string> ModernAuthRepository::IssueForVerifiedAccount(AccountId account, TimePoint)
{
    if (!account)
        return {};
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    _impl->Execute("DELETE FROM forever_bnet_login_ticket WHERE expires_at<=UTC_TIMESTAMP(6) LIMIT 1000");
    for (unsigned attempt = 0; attempt < 3; ++attempt)
    {
        auto token = Detail::MakeToken(TicketPrefix);
        auto digest = Detail::DigestToken(token, TicketPrefix);
        if (!digest)
            return {};
        try
        {
            Statement stmt(_impl->Db.get(), "INSERT INTO forever_bnet_login_ticket(digest,bnet_account_id,issued_at,expires_at) "
                "SELECT ?,id,UTC_TIMESTAMP(6),TIMESTAMPADD(SECOND,?,UTC_TIMESTAMP(6)) FROM forever_bnet_account WHERE id=? AND enabled=1");
            unsigned long length = 0;
            auto lifetime = static_cast<std::uint32_t>(_impl->Lifetime.count());
            std::array params{ Binary(*digest, length), Number(lifetime), Number(account) };
            stmt.Execute(params);
            if (stmt.Affected() == 1)
                return token;
            OPENSSL_cleanse(token.data(), token.size());
            return {};
        }
        catch (MysqlError const& error)
        {
            OPENSSL_cleanse(token.data(), token.size());
            if (error.Code != 1062) // duplicate digest; never replay the same raw token
                throw;
        }
    }
    return {};
}

std::optional<LoginTicketBackend::AccountId> ModernAuthRepository::Lookup(std::string_view token, TimePoint)
{
    auto digest = Detail::DigestToken(token, TicketPrefix);
    if (!digest)
        return {};
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    return _impl->TicketAccount(*digest, false);
}

std::optional<LoginTicketBackend::AccountId> ModernAuthRepository::Consume(std::string_view token, TimePoint)
{
    auto digest = Detail::DigestToken(token, TicketPrefix);
    if (!digest)
        return {};
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    _impl->Execute("START TRANSACTION");
    try
    {
        Statement stmt(_impl->Db.get(), "UPDATE forever_bnet_login_ticket t JOIN forever_bnet_account a ON a.id=t.bnet_account_id "
            "SET t.consumed_at=UTC_TIMESTAMP(6) WHERE t.digest=? AND t.consumed_at IS NULL AND t.revoked_at IS NULL "
            "AND t.expires_at>UTC_TIMESTAMP(6) AND a.enabled=1");
        unsigned long length = 0;
        std::array params{ Binary(*digest, length) };
        stmt.Execute(params);
        if (stmt.Affected() != 1)
        {
            _impl->Execute("ROLLBACK");
            return {};
        }
        auto account = _impl->TicketAccount(*digest, true);
        if (!account)
            throw std::runtime_error("Consumed modern ticket account unavailable");
        _impl->Execute("COMMIT");
        return account;
    }
    catch (...)
    {
        // Never retry a consume whose commit outcome may be uncertain.
        mysql_query(_impl->Db.get(), "ROLLBACK");
        throw;
    }
}

bool ModernAuthRepository::Revoke(std::string_view token)
{
    auto digest = Detail::DigestToken(token, TicketPrefix);
    if (!digest)
        return false;
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), "UPDATE forever_bnet_login_ticket SET revoked_at=UTC_TIMESTAMP(6) "
        "WHERE digest=? AND revoked_at IS NULL");
    unsigned long length = 0;
    std::array params{ Binary(*digest, length) };
    stmt.Execute(params);
    return stmt.Affected() == 1;
}

class ModernCharacterRosterRepository::Impl
{
public:
    explicit Impl(ModernDbOptions const& options) : Db(OpenSecureConnection(options)) { }
    ~Impl() { CloseSecureConnection(Db); }

    Connection Db;
    std::mutex Mutex;
};

ModernCharacterRosterRepository::ModernCharacterRosterRepository(ModernDbOptions const& options)
    : _impl(std::make_unique<Impl>(options)) { }
ModernCharacterRosterRepository::~ModernCharacterRosterRepository() = default;

void ModernCharacterRosterRepository::ValidateSchema()
{
    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement probe(_impl->Db.get(), RosterListSql);
    Statement locationProbe(_impl->Db.get(), CharacterLocationSql);
}

std::optional<std::vector<ModernCharacterSummary>> ModernCharacterRosterRepository::List(World::WorldIdentity identity)
{
    if (!World::ValidWorldIdentity(identity))
        return {};

    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), RosterListSql);
    std::array params{Number(identity.BnetAccount), Number(identity.GameAccount),
        Number(identity.RealmAddress), Number(identity.GameRegion)};
    stmt.Execute(params);

    ModernCharacterSummary row;
    unsigned long guidLength = 0, nameLength = 0;
    std::array<char, 64> name{};
    std::array columns{Binary(row.Guid, guidLength), OutputText(name, nameLength), Number(row.Race),
        Number(row.Class), Number(row.Sex), Number(row.Level), Number(row.Position)};
    auto rows = stmt.Result(columns);
    if (rows > MaxRosterRows)
        return {};

    std::vector<ModernCharacterSummary> result;
    result.reserve(static_cast<std::size_t>(rows));
    while (stmt.Next())
    {
        if (guidLength != row.Guid.size() || !row.Guid.back() || nameLength > 63 ||
            !World::ValidCharacterText(std::string_view(name.data(), nameLength)) || !row.Race || row.Race > 127 ||
            !row.Class || row.Class > 127 || row.Sex > 1 || !row.Level || row.Position > 65535)
            return {};

        row.Name.assign(name.data(), nameLength);
        result.push_back(row);
    }
    if (result.size() != rows)
        return {};

    return result;
}

std::optional<ModernCharacterLocation> ModernCharacterRosterRepository::ReadLocation(
    World::WorldIdentity identity, World::ModernGuid guid)
{
    if (!World::ValidWorldIdentity(identity) || !guid.back())
        return {};

    ThreadScope thread;
    std::lock_guard lock(_impl->Mutex);
    Statement stmt(_impl->Db.get(), CharacterLocationSql);
    unsigned long guidLength = 0;
    std::array params{ Number(identity.BnetAccount), Number(identity.GameAccount), Number(identity.RealmAddress),
        Number(identity.GameRegion), Binary(guid, guidLength), Number(identity.Build) };
    stmt.Execute(params);

    ModernCharacterLocation row{ identity, {}, -1, {}, 0 };
    std::uint32_t build = 0;
    unsigned long returnedGuidLength = 0;
    std::array columns{ Binary(row.Guid, returnedGuidLength), Number(build), Number(row.Map),
        Number(row.Position.X), Number(row.Position.Y), Number(row.Position.Z), Number(row.Position.Orientation),
        Number(row.Revision) };
    std::array<bool, 8> nulls{};
    for (std::size_t i = 0; i < columns.size(); ++i)
        columns[i].is_null = &nulls[i];

    if (stmt.Result(columns) != 1 || !stmt.Next())
        return {};

    for (bool missing : nulls)
        if (missing)
            return {};

    if (returnedGuidLength != row.Guid.size() || row.Guid != guid || build != identity.Build || row.Map < 0 ||
        !row.Revision || !std::isfinite(row.Position.X) || !std::isfinite(row.Position.Y) ||
        !std::isfinite(row.Position.Z) || !std::isfinite(row.Position.Orientation) || stmt.Next())
        return {};

    return row;
}
}
