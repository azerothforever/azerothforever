/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_LOGIN_TICKET_STORE_H
#define AZEROTHFOREVER_BNET_LOGIN_TICKET_STORE_H

#include "OpaqueToken.h"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace Forever::Bnet
{
// Web tickets are distinct from worldserver session keys. The memory and persistent backends share this contract.
class LoginTicketBackend
{
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using AccountId = std::uint64_t;
    virtual ~LoginTicketBackend() = default;
    virtual std::optional<std::string> IssueForVerifiedAccount(AccountId account, TimePoint now) = 0;
    virtual std::optional<AccountId> Lookup(std::string_view token, TimePoint now) = 0;
    virtual std::optional<AccountId> Consume(std::string_view token, TimePoint now) = 0;
    virtual bool Revoke(std::string_view token) = 0;
};

// Process-local short-lived implementation for tests and isolated single-process use.
class LoginTicketStore final : public LoginTicketBackend
{
public:

    explicit LoginTicketStore(std::chrono::seconds lifetime = std::chrono::minutes(5),
        std::size_t capacity = 1024);

    // Only the caller's verified local account can be given a ticket.
    std::optional<std::string> IssueForVerifiedAccount(AccountId account, TimePoint now = Clock::now()) override;
    std::optional<AccountId> Lookup(std::string_view token, TimePoint now = Clock::now()) override;
    std::optional<AccountId> Consume(std::string_view token, TimePoint now = Clock::now()) override;
    bool Revoke(std::string_view token) override;

private:
    struct Ticket
    {
        AccountId Account;
        TimePoint Expires;
    };

    std::optional<AccountId> Find(std::string_view token, TimePoint now, bool consume);

    std::chrono::seconds const _lifetime;
    std::size_t const _capacity;
    std::mutex _mutex;
    std::map<Detail::TokenDigest, Ticket> _tickets;
};
}

#endif
