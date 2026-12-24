/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "LocalLoginService.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace Forever::Bnet
{
namespace
{
constexpr std::string_view ChallengePrefix = "LC-";

char UpperAscii(char c)
{
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

Detail::TokenDigest Fingerprint(Srp2::Registration const& credentials)
{
    // Only this digest (and the proof object's own verifier) is retained while the challenge is pending.
    std::array<std::uint8_t, 288> bytes{};
    std::copy(credentials.PasswordSalt.begin(), credentials.PasswordSalt.end(), bytes.begin());
    std::copy(credentials.PasswordVerifier.begin(), credentials.PasswordVerifier.end(), bytes.begin() + 32);
    Detail::TokenDigest digest{};
    unsigned size = 0;
    int result = EVP_Digest(bytes.data(), bytes.size(), digest.data(), &size, EVP_sha256(), nullptr);
    OPENSSL_cleanse(bytes.data(), bytes.size());
    if (result != 1 || size != digest.size())
        throw std::runtime_error("Local account fingerprint failed");
    return digest;
}
}

std::optional<std::string> NormalizeLocalLogin(std::string_view login)
{
    if (login.empty() || login.size() > 70)
        return {};
    auto at = login.find('@');
    auto name = login.substr(0, at);
    if (name.empty() || name.size() > 64)
        return {};
    if (at != std::string_view::npos)
    {
        auto domain = login.substr(at + 1);
        if (domain.size() != 5 || !std::equal(domain.begin(), domain.end(), "LOCAL", [](char a, char b)
            { return UpperAscii(a) == b; }))
            return {};
    }
    std::string normalized;
    normalized.reserve(name.size() + 6);
    for (char c : name)
    {
        char upper = UpperAscii(c);
        if (!((upper >= 'A' && upper <= 'Z') || (upper >= '0' && upper <= '9') ||
            upper == '.' || upper == '_' || upper == '-'))
            return {};
        normalized += upper;
    }
    normalized += "@LOCAL";
    return normalized;
}

LocalLoginService::LocalLoginService(AccountLookup lookup, AccountActive active,
    std::chrono::seconds lifetime, std::size_t capacity, std::shared_ptr<LoginTicketBackend> tickets)
    : _lookup(std::move(lookup)), _active(std::move(active)), _lifetime(lifetime), _capacity(capacity),
      _tickets(tickets ? std::move(tickets) : std::make_shared<LoginTicketStore>())
{
    if (!_lookup || !_active || lifetime <= std::chrono::seconds::zero() || lifetime > std::chrono::minutes(5) || !capacity)
        throw std::invalid_argument("Invalid local challenge bounds or account source");
    std::string dummyPassword = Detail::MakeToken("D-");
    try
    {
        if (RAND_bytes(_dummyKey.data(), static_cast<int>(_dummyKey.size())) != 1)
            throw std::runtime_error("Local challenge initialization failed");
        _dummyVerifier = Srp2::Register(Srp2::UsernameDigest("DUMMY@LOCAL"), dummyPassword).PasswordVerifier;
        OPENSSL_cleanse(dummyPassword.data(), dummyPassword.size());
    }
    catch (...)
    {
        OPENSSL_cleanse(dummyPassword.data(), dummyPassword.size());
        OPENSSL_cleanse(_dummyKey.data(), _dummyKey.size());
        OPENSSL_cleanse(_dummyVerifier.data(), _dummyVerifier.size());
        throw;
    }
}

LocalLoginService::~LocalLoginService()
{
    OPENSSL_cleanse(_dummyKey.data(), _dummyKey.size());
    OPENSSL_cleanse(_dummyVerifier.data(), _dummyVerifier.size());
}

void LocalLoginService::RemoveExpired(TimePoint now)
{
    std::erase_if(_pending, [now](auto const& entry) { return now >= entry.second.Expires; });
}

Srp2::Salt LocalLoginService::DummySalt(std::string_view login) const
{
    Srp2::Salt salt{};
    unsigned size = 0;
    if (!HMAC(EVP_sha256(), _dummyKey.data(), static_cast<int>(_dummyKey.size()),
        reinterpret_cast<std::uint8_t const*>(login.data()), login.size(), salt.data(), &size) || size != salt.size())
        throw std::runtime_error("Local challenge salt failed");
    return salt;
}

bool LocalLoginService::Eligible(LocalAccount const& account, std::string_view login) const
{
    return account.Id && account.Enabled && account.Login == login && _active(account.Id);
}

std::optional<LoginChallengeReply> LocalLoginService::Begin(std::string_view login, TimePoint now)
{
    auto normalized = NormalizeLocalLogin(login);
    if (!normalized)
        return {};
    {
        std::lock_guard lock(_mutex);
        RemoveExpired(now);
        if (_pending.size() >= _capacity)
            return {};
    }
    auto account = _lookup(*normalized);
    bool real = account && Eligible(*account, *normalized);
    std::unique_ptr<Srp2::Challenge> challenge;
    if (real)
    {
        try
        {
            challenge = std::make_unique<Srp2::Challenge>(account->Credentials.PasswordVerifier);
        }
        catch (std::invalid_argument const&)
        {
            // Corrupt/unsupported verifier is not a valid account for this protocol.
            real = false;
        }
    }
    if (!real)
        challenge = std::make_unique<Srp2::Challenge>(_dummyVerifier);

    LoginChallengeReply reply{ {}, Srp2::UsernameDigest(*normalized),
        real ? account->Credentials.PasswordSalt : DummySalt(*normalized), challenge->PublicB() };
    Pending pending{ *normalized, real ? account->Id : 0,
        real ? Fingerprint(account->Credentials) : Detail::TokenDigest{}, std::move(challenge), now + _lifetime };
    std::lock_guard lock(_mutex);
    RemoveExpired(now);
    if (_pending.size() >= _capacity)
        return {};
    for (unsigned attempt = 0; attempt < 3; ++attempt)
    {
        reply.SessionId = Detail::MakeToken(ChallengePrefix);
        auto digest = Detail::DigestToken(reply.SessionId, ChallengePrefix);
        if (digest && _pending.try_emplace(*digest, std::move(pending)).second)
            return reply;
    }
    return {};
}

std::optional<LoginSuccess> LocalLoginService::Complete(std::string_view sessionId, std::string_view login,
    Srp2::Value const& publicA, Srp2::Proof const& proof, TimePoint now)
{
    auto digest = Detail::DigestToken(sessionId, ChallengePrefix);
    if (!digest)
        return {};
    std::optional<Pending> pending;
    {
        std::lock_guard lock(_mutex);
        auto node = _pending.extract(*digest);
        if (node.empty())
            return {};
        pending.emplace(std::move(node.mapped()));
    }
    // The challenge was consumed before any validation, even if the identity or proof is invalid.
    auto normalized = NormalizeLocalLogin(login);
    if (now >= pending->Expires || !normalized || pending->Login != *normalized)
        return {};
    auto serverProof = pending->Challenge->Verify(publicA, proof);
    if (!serverProof || !pending->Account)
        return {};
    auto account = _lookup(*normalized);
    if (!account || !Eligible(*account, *normalized) || account->Id != pending->Account ||
        Fingerprint(account->Credentials) != pending->Fingerprint)
        return {};
    auto ticket = _tickets->IssueForVerifiedAccount(pending->Account, now);
    if (!ticket)
        return {};
    return LoginSuccess{ std::move(*ticket), *serverProof };
}

void LocalLoginService::DiscardChallenge(std::string_view sessionId)
{
    auto digest = Detail::DigestToken(sessionId, ChallengePrefix);
    if (!digest)
        return;
    std::lock_guard lock(_mutex);
    _pending.erase(*digest);
}

std::optional<LocalLoginService::AccountId> LocalLoginService::LookupTicket(std::string_view ticket, TimePoint now)
{
    auto account = _tickets->Lookup(ticket, now);
    if (account && !_active(*account))
    {
        _tickets->Revoke(ticket);
        return {};
    }
    return account;
}

std::optional<LocalLoginService::AccountId> LocalLoginService::ConsumeTicket(std::string_view ticket, TimePoint now)
{
    auto account = _tickets->Consume(ticket, now);
    if (account && !_active(*account))
        return {};
    return account;
}
}
