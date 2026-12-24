/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Candidate field layout: TrinityCore / Karrz1/ForeverCore@719197e CharacterPackets.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_ROSTER_PACKET_H
#define AZEROTHFOREVER_MODERN_ROSTER_PACKET_H

#include "../Realms/WorldIdentity.h"
#include "ModernCharacterPacket.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace Forever::World
{
inline constexpr std::size_t MaxLocalRosterRows = 64;
inline constexpr std::size_t RosterVisualSlots = 19;

struct RosterVisualItem
{
    std::uint32_t ItemId = 0;
    std::uint32_t TransmogrifiedItemId = 0;
    std::uint8_t Subclass = 0;
    std::uint8_t InventoryType = 0;
    std::uint32_t DisplayId = 0;
    std::uint32_t DisplayEnchantId = 0;
    std::int32_t SecondaryAppearanceId = 0;
    std::uint8_t SheatheCategory = 0;
};

// Explicit candidate record, not a database row. Name views borrow caller data during encoding.
struct ReferenceRosterCharacter
{
    bool Complete = false;
    ModernGuid Guid{};
    std::uint32_t RealmAddress = 0;
    std::uint16_t Slot = 0;
    std::uint8_t Race = 0;
    std::uint8_t Sex = 0;
    std::uint8_t Class = 0;
    std::int16_t Spec = 0;
    std::vector<CustomizationChoice> Customizations;
    std::uint8_t Level = 0;
    std::int32_t Map = 0;
    std::int32_t Zone = 0;
    std::array<float, 3> PreloadPosition{};
    std::uint64_t GuildClubMemberId = 0;
    ModernGuid GuildGuid{};
    std::array<std::uint32_t, 4> Flags{};
    std::uint8_t CantLoginReason = 0;
    std::uint32_t PetDisplayId = 0;
    std::uint32_t PetLevel = 0;
    std::uint32_t PetFamilyId = 0;
    std::array<RosterVisualItem, RosterVisualSlots> VisualItems{};
    std::int32_t SaveVersion = 0;
    std::int64_t CreateTime = 0;
    std::int64_t LastActiveTime = 0;
    std::int32_t LastLoginVersion = 0;
    std::array<std::int32_t, 5> Tabard{};
    std::array<std::uint32_t, 2> ProfessionIds{};
    std::int32_t TimerunningSeason = 0;
    std::uint32_t OverrideScreenId = 0;
    std::uint32_t RealmQueue = 0;
    std::int32_t SuperDistrict = 0;
    std::string_view Name;
    std::string_view Surname;
    bool FirstLogin = false;
    bool RealmInfoFound = false;
    bool RealmOffline = false;
    bool BoostInProgress = false;
    bool RpeAvailable = false;
    std::uint32_t RestrictionFlags = 0;
    std::uint32_t MailCount = 0;
    std::uint32_t MailTypeCount = 0;
    std::uint32_t NoRpeReason = 0;
};

struct RosterClassUnlock
{
    std::uint8_t Class = 0;
    std::uint32_t AchievementId = 0;
    // Bits 0..2: expansion, achievement, entitlement. First flag is first on wire.
    std::uint8_t Flags = 0;
};

struct RosterRaceUnlock
{
    std::uint8_t Race = 0;
    std::vector<RosterClassUnlock> Classes;
    // Bits 0..6: license, achievement, heritage, entitlement, hidden, balance disabled, no classes.
    std::uint8_t Flags = 0;
};

struct RosterConditionalAppearance
{
    std::int32_t AchievementId = 0;
    std::int32_t Type = 0;
};

struct RosterRaceLimit
{
    std::uint8_t Race = 0;
    std::uint8_t Reason = 0;
};

struct ReferenceRosterSnapshot
{
    bool Complete = false;
    // Explicitly confirm unsupported sections are absent; no silently omitted data.
    bool UnsupportedSectionsEmpty = false;
    bool RestrictedNewPlayer = false;
    bool NewcomerChatCompleted = false;
    bool RestrictedTrial = false;
    bool AccountLapsed = false;
    bool ForceSort = false;
    std::int32_t MaxLevel = 0;
    std::int32_t SuperDistrict = 0;
    std::optional<std::uint32_t> ClassDisableMask;
    std::vector<ReferenceRosterCharacter> Characters;
    std::vector<RosterRaceUnlock> RaceUnlocks;
    std::vector<RosterConditionalAppearance> ConditionalAppearances;
    std::vector<RosterRaceLimit> RaceLimits;
};

// Reference-only success payload. Not bound to a live opcode or the incomplete DB roster.
std::optional<std::vector<std::uint8_t>> EncodeReferenceRoster(WorldIdentity const& identity,
    ReferenceRosterSnapshot const& snapshot);
}

#endif
