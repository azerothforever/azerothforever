/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Protocol shape reference: TrinityCore / Karrz1/ForeverCore@719197e AuthenticationPackets.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_WORLD_AUTH_PACKET_H
#define AZEROTHFOREVER_MODERN_WORLD_AUTH_PACKET_H

#include "ModernWorldFrame.h"
#include <array>
#include <vector>

namespace Forever::World
{
inline constexpr std::size_t ChallengePayloadBytes = 65;
inline constexpr std::size_t AuthSessionFixedBytes = 81;
inline constexpr std::size_t MaxRealmJoinTicketBytes = 1024;

struct AuthChallenge
{
    std::array<std::uint8_t, 32> DosChallenge{};
    std::array<std::uint8_t, 32> ServerChallenge{};
    std::uint8_t DosZeroBits = 0;
};

// Borrows exact packet bytes, not an authenticated identity.
struct AuthSessionView
{
    std::uint64_t DosResponse;
    std::uint32_t Region;
    std::uint32_t Site;
    std::uint32_t Realm;
    std::span<std::uint8_t const> LocalChallenge;
    std::span<std::uint8_t const> Digest;
    bool UseIPv6;
    std::span<std::uint8_t const> Ticket;
};

std::optional<AuthChallenge> GenerateAuthChallenge(std::uint8_t dosZeroBits) noexcept;
std::array<std::uint8_t, ChallengePayloadBytes> EncodeAuthChallenge(AuthChallenge const& challenge) noexcept;
std::optional<AuthSessionView> DecodeAuthSession(std::span<std::uint8_t const> payload) noexcept;
std::optional<std::vector<std::uint8_t>> EncodePlaintextFrame(std::uint32_t opcode,
    std::span<std::uint8_t const> payload);
}

#endif
