/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_LOCAL_LOGIN_SERVICE_H
#define AZEROTHFOREVER_BNET_LOCAL_LOGIN_SERVICE_H

#include "LoginTicketStore.h"
#include "Srp2.h"
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace Forever::Bnet
{
std::optional<std::string> NormalizeLocalLogin(std::string_view login);

struct LocalAccount
{
    LoginTicketStore::AccountId Id;
    std::string Login;
    Srp2::Registration Credentials;
    bool Enabled;
};

struct LoginChallengeReply
{
    std::string SessionId;
    std::string Username;
    Srp2::Salt Salt;
    Srp2::Value PublicB;
};

struct LoginSuccess
{
    std::string Ticket;
    Srp2::Proof ServerProof;
};

// Process-local authentication state. Account lookup callbacks must be thread-safe; no DB or listener is opened here.
class LocalLoginService
{
public:
    using TimePoint = LoginTicketStore::TimePoint;
    using AccountId = LoginTicketStore::AccountId;
    using AccountLookup = std::function<std::optional<LocalAccount>(std::string_view)>;
    using AccountActive = std::function<bool(AccountId)>;

    LocalLoginService(AccountLookup lookup, AccountActive active,
        std::chrono::seconds lifetime = std::chrono::seconds(60), std::size_t capacity = 256,
        std::shared_ptr<LoginTicketBackend> tickets = {});
    ~LocalLoginService();

    std::optional<LoginChallengeReply> Begin(std::string_view login, TimePoint now);
    std::optional<LoginSuccess> Complete(std::string_view sessionId, std::string_view login,
        Srp2::Value const& publicA, Srp2::Proof const& proof, TimePoint now);
    void DiscardChallenge(std::string_view sessionId);
    std::optional<AccountId> LookupTicket(std::string_view ticket, TimePoint now);
    std::optional<AccountId> ConsumeTicket(std::string_view ticket, TimePoint now);

private:
    struct Pending
    {
        std::string Login;
        AccountId Account;
        Detail::TokenDigest Fingerprint;
        std::unique_ptr<Srp2::Challenge> Challenge;
        TimePoint Expires;
    };

    void RemoveExpired(TimePoint now);
    Srp2::Salt DummySalt(std::string_view login) const;
    bool Eligible(LocalAccount const& account, std::string_view login) const;

    AccountLookup _lookup;
    AccountActive _active;
    std::chrono::seconds const _lifetime;
    std::size_t const _capacity;
    std::array<std::uint8_t, 32> _dummyKey{};
    Srp2::Value _dummyVerifier{};
    std::mutex _mutex;
    std::map<Detail::TokenDigest, Pending> _pending;
    std::shared_ptr<LoginTicketBackend> _tickets;
};
}

#endif
