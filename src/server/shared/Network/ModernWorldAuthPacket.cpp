/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Protocol shape reference: TrinityCore / Karrz1/ForeverCore@719197e AuthenticationPackets.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldAuthPacket.h"
#include <openssl/rand.h>
#include <algorithm>

namespace Forever::World
{
namespace
{
std::uint64_t ReadLE(std::span<std::uint8_t const> bytes) noexcept
{
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i)
        value |= std::uint64_t(bytes[i]) << (8 * i);
    return value;
}

void WriteLE32(std::span<std::uint8_t> bytes, std::uint32_t value) noexcept
{
    for (std::size_t i = 0; i < 4; ++i)
        bytes[i] = std::uint8_t(value >> (8 * i));
}
}

std::optional<AuthChallenge> GenerateAuthChallenge(std::uint8_t dosZeroBits) noexcept
{
    AuthChallenge challenge;
    if (dosZeroBits > 32 ||
        RAND_bytes(challenge.DosChallenge.data(), static_cast<int>(challenge.DosChallenge.size())) != 1 ||
        RAND_bytes(challenge.ServerChallenge.data(), static_cast<int>(challenge.ServerChallenge.size())) != 1)
        return {};
    challenge.DosZeroBits = dosZeroBits;
    return challenge;
}

std::array<std::uint8_t, ChallengePayloadBytes> EncodeAuthChallenge(AuthChallenge const& challenge) noexcept
{
    std::array<std::uint8_t, ChallengePayloadBytes> result{};
    std::copy(challenge.DosChallenge.begin(), challenge.DosChallenge.end(), result.begin());
    std::copy(challenge.ServerChallenge.begin(), challenge.ServerChallenge.end(), result.begin() + 32);
    result.back() = challenge.DosZeroBits;
    return result;
}

std::optional<AuthSessionView> DecodeAuthSession(std::span<std::uint8_t const> payload) noexcept
{
    if (payload.size() < AuthSessionFixedBytes || payload.size() > AuthSessionFixedBytes + MaxRealmJoinTicketBytes)
        return {};
    auto region = static_cast<std::uint32_t>(ReadLE(payload.subspan(8, 4)));
    auto site = static_cast<std::uint32_t>(ReadLE(payload.subspan(12, 4)));
    auto realm = static_cast<std::uint32_t>(ReadLE(payload.subspan(16, 4)));
    auto size = static_cast<std::uint32_t>(ReadLE(payload.subspan(77, 4)));
    std::uint8_t ipv6 = payload[76];
    if (!region || region > 255 || !site || site > 255 || !realm || realm > 65535 ||
        (ipv6 & 0x7F) || !size || size > MaxRealmJoinTicketBytes || size != payload.size() - AuthSessionFixedBytes)
        return {};
    return AuthSessionView{ReadLE(payload.first(8)), region, site, realm,
        payload.subspan(20, 32), payload.subspan(52, 24), (ipv6 & 0x80) != 0,
        payload.subspan(AuthSessionFixedBytes, size)};
}

std::optional<std::vector<std::uint8_t>> EncodePlaintextFrame(std::uint32_t opcode,
    std::span<std::uint8_t const> payload)
{
    if (!opcode || payload.size() >= NormalPayloadLimit - OpcodeBytes)
        return {};
    std::vector<std::uint8_t> bytes(HeaderBytes + OpcodeBytes + payload.size());
    WriteLE32(std::span(bytes).first(4), static_cast<std::uint32_t>(OpcodeBytes + payload.size()));
    WriteLE32(std::span(bytes).subspan(HeaderBytes, OpcodeBytes), opcode);
    std::copy(payload.begin(), payload.end(), bytes.begin() + HeaderBytes + OpcodeBytes);
    return bytes;
}
}
