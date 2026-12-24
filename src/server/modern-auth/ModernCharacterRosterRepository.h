/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_CHARACTER_ROSTER_REPOSITORY_H
#define AZEROTHFOREVER_MODERN_CHARACTER_ROSTER_REPOSITORY_H

#include "../shared/Network/ModernCharacterPacket.h"
#include "../shared/Network/ModernMovementPacket.h"
#include "ModernAuthRepository.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Forever::Bnet
{
struct ModernCharacterSummary
{
    World::ModernGuid Guid{};
    std::string Name;
    std::uint8_t Race = 0;
    std::uint8_t Class = 0;
    std::uint8_t Sex = 0;
    std::uint8_t Level = 0;
    std::uint32_t Position = 0;
};

// Saved location candidate only. It is not evidence of terrain availability or permission to enter the world.
struct ModernCharacterLocation
{
    World::WorldIdentity Identity;
    World::ModernGuid Guid;
    std::int32_t Map;
    World::WorldPosition Position;
    std::uint64_t Revision;
};

// Separate read-only characters connection. Call on bounded work, never the socket IO strand.
class ModernCharacterRosterRepository
{
public:
    explicit ModernCharacterRosterRepository(ModernDbOptions const& options);
    ~ModernCharacterRosterRepository();
    ModernCharacterRosterRepository(ModernCharacterRosterRepository const&) = delete;
    ModernCharacterRosterRepository& operator=(ModernCharacterRosterRepository const&) = delete;

    void ValidateSchema();
    // Only the identity supplied by an ACK-complete gate is authorized by the caller.
    // nullopt means invalid or inconsistent data; an empty vector means a successful empty result.
    // Database errors throw and must be handled as unavailable, never mapped to an empty roster.
    std::optional<std::vector<ModernCharacterSummary>> List(World::WorldIdentity identity);
    // Missing / invalid candidate is nullopt; database errors throw.
    std::optional<ModernCharacterLocation> ReadLocation(World::WorldIdentity identity, World::ModernGuid guid);

private:
    class Impl;
    std::unique_ptr<Impl> _impl;
};
}

#endif
