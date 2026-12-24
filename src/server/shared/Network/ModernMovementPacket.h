/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Candidate wire layouts reference TrinityCore / Karrz1/ForeverCore@719197e.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_MOVEMENT_PACKET_H
#define AZEROTHFOREVER_MODERN_MOVEMENT_PACKET_H

#include "ModernCharacterPacket.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace Forever::World
{
struct WorldPosition
{
    float X, Y, Z, Orientation;
    bool operator==(WorldPosition const&) const = default;
};

struct WorldInitialization
{
    std::int32_t Map;
    WorldPosition Position;
    std::uint32_t Reason;
};

struct FallDirection
{
    float Sin, Cos, HorizontalSpeed;
};

struct FallCandidate
{
    std::uint32_t Time;
    float VerticalSpeed;
    std::optional<FallDirection> Direction;
};

// Decoded wire values only, not validated or authorized gameplay state.
struct MovementCandidate
{
    ModernGuid Guid;
    std::uint64_t Flags;
    std::uint32_t Time;
    WorldPosition Position;
    float Pitch, StepUp;
    std::uint32_t MoveIndex;
    float Gravity;
    std::optional<FallCandidate> Fall;
};

std::optional<std::array<std::uint8_t, 24>> EncodeWorldInitialization(WorldInitialization const& state) noexcept;
std::optional<ModernGuid> DecodeActiveMover(std::span<std::uint8_t const> payload) noexcept;
std::optional<MovementCandidate> DecodeMovementCandidate(std::span<std::uint8_t const> payload) noexcept;
}

#endif
