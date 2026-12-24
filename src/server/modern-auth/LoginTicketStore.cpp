/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "LoginTicketStore.h"
#include <stdexcept>

namespace Forever::Bnet
{
namespace
{
constexpr std::string_view TicketPrefix = "TC-";
}

LoginTicketStore::LoginTicketStore(std::chrono::seconds lifetime, std::size_t capacity)
    : _lifetime(lifetime), _capacity(capacity)
{
    if (lifetime <= std::chrono::seconds::zero() || lifetime > std::chrono::hours(1) || !capacity)
        throw std::invalid_argument("Invalid login ticket bounds");
}

std::optional<std::string> LoginTicketStore::IssueForVerifiedAccount(AccountId account, TimePoint now)
{
    if (!account)
        return {};
    std::lock_guard lock(_mutex);
    std::erase_if(_tickets, [now](auto const& entry) { return now >= entry.second.Expires; });
    if (_tickets.size() >= _capacity)
        return {};

    // A cryptographic collision is exceedingly unlikely; bounded retries fail closed.
    for (unsigned attempt = 0; attempt < 3; ++attempt)
    {
        std::string token = Detail::MakeToken(TicketPrefix);
        auto digest = Detail::DigestToken(token, TicketPrefix);
        if (digest && _tickets.emplace(*digest, Ticket{ account, now + _lifetime }).second)
            return token;
    }
    return {};
}

std::optional<LoginTicketStore::AccountId> LoginTicketStore::Find(std::string_view token, TimePoint now,
    bool consume)
{
    auto digest = Detail::DigestToken(token, TicketPrefix);
    if (!digest)
        return {};
    std::lock_guard lock(_mutex);
    auto it = _tickets.find(*digest);
    if (it == _tickets.end())
        return {};
    if (now >= it->second.Expires)
    {
        _tickets.erase(it);
        return {};
    }
    AccountId account = it->second.Account;
    if (consume)
        _tickets.erase(it);
    return account;
}

std::optional<LoginTicketStore::AccountId> LoginTicketStore::Lookup(std::string_view token, TimePoint now)
{
    return Find(token, now, false);
}

std::optional<LoginTicketStore::AccountId> LoginTicketStore::Consume(std::string_view token, TimePoint now)
{
    return Find(token, now, true);
}

bool LoginTicketStore::Revoke(std::string_view token)
{
    auto digest = Detail::DigestToken(token, TicketPrefix);
    if (!digest)
        return false;
    std::lock_guard lock(_mutex);
    return _tickets.erase(*digest) != 0;
}
}
