/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_AUTH_REPOSITORY_H
#define AZEROTHFOREVER_MODERN_AUTH_REPOSITORY_H

#include "LocalLoginService.h"
#include "ModernRealmCatalog.h"
#include <memory>
#include <string>
#include <vector>

namespace Forever::Bnet
{
// One per standalone modern service, initialized before threads and destroyed after connections.
class ModernMysqlLibrary
{
public:
    ModernMysqlLibrary();
    ~ModernMysqlLibrary();
    ModernMysqlLibrary(ModernMysqlLibrary const&) = delete;
    ModernMysqlLibrary& operator=(ModernMysqlLibrary const&) = delete;
};

struct ModernDbOptions
{
    std::string Host;
    unsigned Port = 3306;
    std::string User;
    std::string Password;
    std::string Database;
    std::string CertificateAuthority; // mandatory for TCP with VERIFY_IDENTITY
    std::string SharedMemoryName; // explicitly local Windows transport; no TCP fallback
};

struct DatabaseGameAccount
{
    std::uint64_t Id;
    std::string DisplayName;
    std::uint32_t Expansion;
    std::uint32_t Region;
};

// Storage binding only. Does not represent proof, signer trust or World readiness.
struct WorldGrantBinding
{
    std::uint64_t BnetAccount;
    std::uint32_t GameAccount;
    std::uint32_t RealmAddress;
    std::uint32_t GameRegion;
    std::uint32_t Build;
    std::uint32_t PlatformType;
    std::uint32_t ClientArch;
    std::uint32_t ClientType;
    bool operator==(WorldGrantBinding const&) const = default;
};

// Dedicated secure synchronous DB connection. Production socket workers must offload these bounded calls.
// SQL UTC timestamps, not caller-supplied monotonic time, control persisted ticket expiry/consumption.
class ModernAuthRepository final : public LoginTicketBackend
{
public:
    explicit ModernAuthRepository(ModernDbOptions const& options,
        std::chrono::seconds ticketLifetime = std::chrono::minutes(5));
    ~ModernAuthRepository() override;
    ModernAuthRepository(ModernAuthRepository const&) = delete;
    ModernAuthRepository& operator=(ModernAuthRepository const&) = delete;

    // Prepare schema/access probes without executing writes.
    void ValidateSchema();
    std::vector<ModernRealmInfo> LoadRealmCatalog();

    // Future trusted issuer/World verifier only; current bnetserver does not expose these.
    void ValidateWorldGrantSchema();
    std::optional<std::string> IssueWorldGrant(WorldGrantBinding binding);
    std::optional<WorldGrantBinding> LookupWorldGrant(std::string_view token);
    bool ConsumeWorldGrant(std::string_view token, WorldGrantBinding expected);
    bool RevokeWorldGrant(std::string_view token);
    std::optional<LocalAccount> AccountByLogin(std::string_view login);
    bool AccountActive(AccountId id);
    std::vector<DatabaseGameAccount> GameAccounts(AccountId id);

    std::optional<std::string> IssueForVerifiedAccount(AccountId account, TimePoint now) override;
    std::optional<AccountId> Lookup(std::string_view token, TimePoint now) override;
    std::optional<AccountId> Consume(std::string_view token, TimePoint now) override;
    bool Revoke(std::string_view token) override;

private:
    class Impl;
    std::unique_ptr<Impl> _impl;
};
}

#endif
