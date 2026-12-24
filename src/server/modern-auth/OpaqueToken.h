/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_OPAQUE_TOKEN_H
#define AZEROTHFOREVER_BNET_OPAQUE_TOKEN_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Forever::Bnet::Detail
{
using TokenDigest = std::array<std::uint8_t, 32>;

// Fixed 160-bit opaque secret represented as the type prefix and 40 uppercase hex digits.
std::string MakeToken(std::string_view prefix);
std::optional<TokenDigest> DigestToken(std::string_view token, std::string_view prefix);
}

#endif
