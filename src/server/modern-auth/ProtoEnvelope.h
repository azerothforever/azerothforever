/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_PROTO_ENVELOPE_H
#define AZEROTHFOREVER_BNET_PROTO_ENVELOPE_H

#include "BnetRpcFrame.h"
#include "bnet_connect.pb.h"
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace Forever::Bnet::Detail
{
inline std::vector<std::uint8_t> Encode(::forever::bnet::wire::Header const& header, std::string_view payload = {})
{
    std::string encoded;
    if (header.size() != payload.size() || payload.size() > MaxRpcPayloadBytes ||
        !header.SerializeToString(&encoded) || encoded.empty() || encoded.size() > std::numeric_limits<std::uint16_t>::max())
        return {};
    std::vector<std::uint8_t> bytes{ std::uint8_t(encoded.size() >> 8), std::uint8_t(encoded.size()) };
    bytes.insert(bytes.end(), encoded.begin(), encoded.end());
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    return bytes;
}
}

#endif
