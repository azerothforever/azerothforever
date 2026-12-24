/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Candidate wire layouts reference TrinityCore / Karrz1/ForeverCore@719197e.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_CHARACTER_PACKET_H
#define AZEROTHFOREVER_MODERN_CHARACTER_PACKET_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace Forever::World
{
using ModernGuid = std::array<std::uint8_t, 16>;

struct PackedGuid
{
    ModernGuid Value;
    std::size_t Consumed;
};

std::optional<PackedGuid> DecodePackedGuid(std::span<std::uint8_t const> bytes) noexcept;
std::optional<std::vector<std::uint8_t>> EncodePackedGuid(ModernGuid const& guid);

inline constexpr std::size_t MaxCustomizations = 250;

struct CustomizationChoice
{
    std::uint32_t Option;
    std::uint32_t Choice;
    bool operator==(CustomizationChoice const&) const = default;
};

// String views borrow the checked payload. Values are requests, never authorized character properties.
struct CharacterCreateRequest
{
    std::string_view Name;
    std::string_view Surname;
    std::uint8_t Race = 0;
    std::uint8_t Class = 0;
    std::uint8_t Sex = 0;
    bool TrialBoost = false;
    bool UseNpe = false;
    bool HardcoreSelfFound = false;
    std::uint8_t UnknownFlags = 0;
    std::int32_t Unknown = 0;
    std::int32_t Season = 0;
    std::optional<std::int32_t> Template;
    std::vector<CustomizationChoice> Customizations;
};

struct PlayerLoginRequest
{
    ModernGuid Guid;
    float FarClip;
    bool Rpe;
};

// Candidate reference shape, not verified 71619 opcodes or production authorization.
bool DecodeCharacterListRequest(std::span<std::uint8_t const> payload) noexcept;
std::array<std::uint8_t, 30> EncodeCharacterListUnavailable() noexcept;
std::optional<CharacterCreateRequest> DecodeCharacterCreate(std::span<std::uint8_t const> payload);
std::optional<PlayerLoginRequest> DecodePlayerLogin(std::span<std::uint8_t const> payload) noexcept;
}

#endif
