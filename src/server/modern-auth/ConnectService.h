/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_CONNECT_SERVICE_H
#define AZEROTHFOREVER_BNET_CONNECT_SERVICE_H

#include "BnetRpcFrame.h"
#include <string>
#include <string_view>
#include <vector>

namespace Forever::Bnet
{
inline constexpr std::uint32_t ConnectionServiceHash = 0x65446991;
inline constexpr std::uint32_t ConnectMethod = 1;
inline constexpr std::uint32_t KeepAliveMethod = 5;

struct TransportId
{
    std::uint32_t Label;
    std::uint32_t Epoch;
};

// One instance per TLS connection. Connected is only transport state, never account authorization.
class ConnectService
{
public:
    ConnectService(TransportId server, TransportId session);
    std::vector<std::uint8_t> Handle(RpcFrame const& request, std::uint64_t nowMilliseconds);
    bool IsConnected() const noexcept { return _connected; }
    std::string_view Ciid() const noexcept { return _ciid; }

private:
    TransportId _server;
    TransportId _session;
    std::string _ciid;
    bool _connected = false;
};
}

#endif
