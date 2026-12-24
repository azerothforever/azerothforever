/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_BNET_SESSION_H
#define AZEROTHFOREVER_MODERN_BNET_SESSION_H

#include "ConnectService.h"
#include "LocalLoginService.h"
#include "ModernGameUtilities.h"
#include <array>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace Forever::Bnet
{
inline constexpr std::uint32_t AuthenticationServiceV2Hash = 0xC02F8216;
inline constexpr std::uint32_t AuthenticationListenerV2Hash = 0x9DA8116B;
inline constexpr std::uint32_t WoWTitleId = 0x00576F57; // FourCC "WoW", reference left-shift construction

// Called serially by the per-TLS-connection transport. Does not open a listener or connect to MySQL.
class ModernBnetSession
{
public:
    using Bytes = std::vector<std::uint8_t>;
    using Reply = std::optional<Bytes>;
    using TimePoint = LoginTicketStore::TimePoint;
    using AccountId = LoginTicketStore::AccountId;
    using GameAccounts = std::function<std::vector<AuthorizedGameAccount>(AccountId)>;

    ModernBnetSession(TransportId server, TransportId session, LocalLoginService& login,
        std::string httpsLoginUrl, GameAccounts accounts, std::shared_ptr<ModernRealmCatalog const> catalog = {});
    ~ModernBnetSession();

    Reply Handle(RpcFrame const& frame, TimePoint now, std::uint64_t nowMilliseconds);
    std::optional<AccountId> AuthenticatedAccount() const noexcept { return _account; }

private:
    enum class State { Fresh, AwaitingToken, Authenticated, Rejected };
    Reply Status(std::uint32_t token, std::uint32_t error, std::string_view payload = {}) const;
    Reply Challenge(std::uint32_t token);
    Reply Authenticate(std::uint32_t token, std::string_view ticket, TimePoint now);
    Reply NotifyAndReply(std::uint32_t token, std::uint32_t method, std::string const& payload, bool ackFirst);

    ConnectService _connect;
    LocalLoginService& _login;
    std::string _httpsLoginUrl;
    GameAccounts _accounts;
    ModernGameUtilities _utilities;
    State _state = State::Fresh;
    TimePoint _expires{};
    unsigned _attempts = 0;
    std::uint32_t _nextNotification = 1;
    std::set<std::uint32_t> _pendingAcks;
    std::optional<AccountId> _account;
    std::array<std::uint8_t, 64> _sessionKey{};
};
}

#endif
