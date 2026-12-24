/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_WORLD_ENTRY_CANDIDATE_H
#define AZEROTHFOREVER_MODERN_WORLD_ENTRY_CANDIDATE_H

#include "../Realms/WorldIdentity.h"
#include "ModernMovementPacket.h"
#include <cstdint>
#include <optional>

namespace Forever::World
{
// Saved location candidate only. It is not evidence of terrain availability or entry permission.
struct ModernCharacterLocation
{
    WorldIdentity Identity;
    ModernGuid Guid;
    std::int32_t Map;
    WorldPosition Position;
    std::uint64_t Revision;
    bool operator==(ModernCharacterLocation const&) const = default;
};

struct TerrainPointEvidence
{
    float Height;
    std::uint32_t Area;
    bool Hole;
};

// Values supplied by an independent local verification procedure, never a client packet.
struct WorldEntryTerrainEvidence
{
    std::uint32_t Build;
    std::int32_t Map;
    std::uint16_t TileX, TileY;
    std::uint32_t Wdt, Root;
    float X, Y;
    TerrainPointEvidence Source, Native;
};

enum class WorldEntryAssessment
{
    InvalidScope,
    InvalidRequest,
    InvalidPosition,
    EvidenceUnavailable,
    EvidenceMismatch,
    HeightMismatch,
    CandidateGeometryMatch,
    NavigationUnavailable,
    CandidateLocalGeometryMatch
};

struct WorldEntryWmoSupport
{
    std::uint32_t Parent, Root, Group;
    float Floor, Ceiling;
};

struct WorldEntryGroundProjection
{
    float X, Y, Z, Distance;
    bool Ground;
};

// Independently verified, location-bound local evidence; not a client-supplied record.
struct WorldEntryLocalGeometry
{
    ModernCharacterLocation Location;
    WorldEntryTerrainEvidence Terrain;
    bool StaticHit, VerticalLos;
    std::optional<WorldEntryWmoSupport> SourceWmo, NativeWmo;
    std::optional<WorldEntryGroundProjection> Navigation;
};

// Pure candidate geometry classification, not a production authentication or movement decision.
WorldEntryAssessment AssessWorldEntryCandidate(WorldIdentity const& identity, PlayerLoginRequest const& request,
    ModernCharacterLocation const& location, std::optional<WorldEntryTerrainEvidence> const& evidence) noexcept;

// A local support and ground projection classification, never an entry authorization.
WorldEntryAssessment AssessWorldEntryLocalGeometry(WorldIdentity const& identity, PlayerLoginRequest const& request,
    ModernCharacterLocation const& location, std::optional<WorldEntryLocalGeometry> const& evidence) noexcept;
}

#endif
