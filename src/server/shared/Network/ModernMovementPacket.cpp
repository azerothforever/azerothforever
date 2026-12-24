/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Candidate wire layouts reference TrinityCore / Karrz1/ForeverCore@719197e.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernMovementPacket.h"
#include <bit>
#include <cmath>
#include <cstddef>
#include <initializer_list>

namespace Forever::World
{
namespace
{
using Bytes = std::span<std::uint8_t const>;

// Only used after the fixed base or fall section size has been checked.
template<class T>
T LittleEndian(Bytes bytes, std::size_t offset)
{
    T value = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i)
        value |= T(bytes[offset + i]) << (i * 8);

    return value;
}

float ReadFloat(Bytes bytes, std::size_t offset)
{
    return std::bit_cast<float>(LittleEndian<std::uint32_t>(bytes, offset));
}

bool Finite(WorldPosition const& p)
{
    return std::isfinite(p.X) && std::isfinite(p.Y) && std::isfinite(p.Z) && std::isfinite(p.Orientation);
}

constexpr std::uint64_t FallFlags = 0x1800;
constexpr std::uint64_t CandidateFlags = 0x1FF | FallFlags | 0x80000000ULL;

bool ValidFlags(std::uint64_t flags)
{
    if (flags & ~CandidateFlags)
        return false;

    for (std::uint64_t pair : { 0x3ULL, 0xCULL, 0x30ULL, 0xC0ULL })
        if ((flags & pair) == pair)
            return false;

    return true;
}
}

std::optional<std::array<std::uint8_t, 24>> EncodeWorldInitialization(WorldInitialization const& state) noexcept
{
    if (state.Map < 0 || !Finite(state.Position))
        return {};

    std::array<std::uint32_t, 6> fields{
        static_cast<std::uint32_t>(state.Map), std::bit_cast<std::uint32_t>(state.Position.X),
        std::bit_cast<std::uint32_t>(state.Position.Y), std::bit_cast<std::uint32_t>(state.Position.Z),
        std::bit_cast<std::uint32_t>(state.Position.Orientation), state.Reason };
    std::array<std::uint8_t, 24> out{};
    for (std::size_t i = 0; i < fields.size(); ++i)
        for (unsigned j = 0; j < 4; ++j)
            out[i * 4 + j] = static_cast<std::uint8_t>(fields[i] >> (8 * j));

    return out;
}

std::optional<ModernGuid> DecodeActiveMover(Bytes payload) noexcept
{
    auto guid = DecodePackedGuid(payload);
    if (!guid || !guid->Value.back() || guid->Consumed != payload.size())
        return {};

    return guid->Value;
}

std::optional<MovementCandidate> DecodeMovementCandidate(Bytes payload) noexcept
{
    constexpr std::size_t BaseSize = 50;
    auto guid = DecodePackedGuid(payload);
    if (!guid || !guid->Value.back())
        return {};

    Bytes base = payload.subspan(guid->Consumed);
    if (base.size() < BaseSize || base.size() > BaseSize + 21)
        return {};

    MovementCandidate result{ guid->Value, LittleEndian<std::uint64_t>(base, 0),
        LittleEndian<std::uint32_t>(base, 8),
        { ReadFloat(base, 12), ReadFloat(base, 16), ReadFloat(base, 20), ReadFloat(base, 24) },
        ReadFloat(base, 28), ReadFloat(base, 32), LittleEndian<std::uint32_t>(base, 40), ReadFloat(base, 44), {} };
    if (!ValidFlags(result.Flags) || !Finite(result.Position) || !std::isfinite(result.Pitch) ||
        !std::isfinite(result.StepUp) || !std::isfinite(result.Gravity) || LittleEndian<std::uint32_t>(base, 36) ||
        (base[48] & ~0x20) || base[49])
        return {};

    bool hasFall = (base[48] & 0x20) != 0;
    bool falling = (result.Flags & FallFlags) != 0;
    if (!hasFall)
        return !falling && base.size() == BaseSize ? std::optional(result) : std::nullopt;

    Bytes fall = base.subspan(BaseSize);
    if (fall.size() < 9 || (fall[8] & 0x7F))
        return {};

    bool direction = (fall[8] & 0x80) != 0;
    if (direction != falling || fall.size() != (direction ? 21 : 9))
        return {};

    FallCandidate data{ LittleEndian<std::uint32_t>(fall, 0), ReadFloat(fall, 4), {} };
    if (!std::isfinite(data.VerticalSpeed))
        return {};

    if (direction)
    {
        FallDirection values{ ReadFloat(fall, 9), ReadFloat(fall, 13), ReadFloat(fall, 17) };
        if (!std::isfinite(values.Sin) || !std::isfinite(values.Cos) || !std::isfinite(values.HorizontalSpeed))
            return {};

        data.Direction = values;
    }
    result.Fall = data;
    return result;
}
}
