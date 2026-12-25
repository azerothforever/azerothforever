/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_WORLD_CANDIDATE_STATE_H
#define AZEROTHFOREVER_MODERN_WORLD_CANDIDATE_STATE_H

#include "ModernWorldEntryCandidate.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Forever::World
{
enum class MovementObservation
{
    NotReady,
    InvalidScope,
    InvalidPayload,
    InvalidPosition,
    NonIncreasingSequence,
    StationaryObservation,
    PositionNeedsEvidence
};

enum class LocalEntityKind : std::uint8_t { Creature, GameObject };
enum class StaticRayStatus : std::uint8_t { Unknown, Clear, Blocked };
enum class GroundRayStatus : std::uint8_t { Unknown, Above, Below, Crossing };
enum class DisplayHeaderStatus : std::uint8_t { Unknown, Md21, Wmo17, Encrypted, NotFound };

enum class LocalEntityAssessment
{
    EvidenceUnavailable,
    LocalObstruction,
    BelowTerrainNeedsSupport,
    DisplayUnresolved,
    CandidateLocalEvidenceMatch
};

struct LocalEntityTile
{
    std::uint32_t Build;
    std::int32_t Map;
    std::uint16_t TileX, TileY;
    std::uint32_t Wdt, Root;
    bool operator==(LocalEntityTile const&) const = default;
};

// Legacy snapshot key only; no inferred modern GUID or spawn/phase meaning.
struct LocalEntitySnapshot
{
    LocalEntityKind Kind;
    std::uint32_t LegacyGuid;
    std::int32_t Map;
    WorldPosition Position;
    bool operator==(LocalEntitySnapshot const&) const = default;
};

struct LocalEntityEvidence
{
    ModernCharacterLocation Origin;
    LocalEntityTile Tile;
    LocalEntitySnapshot Entity;
    StaticRayStatus Static;
    GroundRayStatus Ground;
    std::uint32_t DisplayId, FileDataId;
    DisplayHeaderStatus Header;
};

struct LocalEntityCandidate
{
    LocalEntitySnapshot Entity;
    std::optional<LocalEntityEvidence> Evidence;
};

// Trusted offline adapter supplies the full origin and tile of all evidence in this batch.
struct LocalEntityBatch
{
    ModernCharacterLocation Origin;
    LocalEntityTile Tile;
    std::span<LocalEntityCandidate const> Candidates;
};

enum class LocalMovementAssessment
{
    NotReady,
    InvalidScope,
    NoPendingObservation,
    UnsupportedObservation,
    OutsideBound,
    EvidenceUnavailable,
    EvidenceMismatch,
    LocalObstruction,
    CandidatePositionAdvanced
};

// Independently verified offline data only, never a packet or a gameplay permission.
struct LocalMovementWmoEvidence
{
    WorldEntryWmoSupport FromSource, FromNative, ToSource, ToNative;
    bool FromVerticalLos, ToVerticalLos;
};

struct LocalMovementEvidence
{
    ModernCharacterLocation SavedLocation;
    LocalEntityTile Tile;
    WorldPosition From, To;
    std::uint32_t Time, MoveIndex;
    WorldEntryTerrainEvidence FromTerrain, ToTerrain;
    WorldEntryGroundProjection FromProjection, ToProjection;
    StaticRayStatus Static;
    GroundRayStatus Ground;
    bool CompletePath;
    std::uint16_t PathPolygons, PathPoints;
    float PathLength;
    std::optional<LocalMovementWmoEvidence> Wmo = std::nullopt;
};
// Offline candidate state only. The caller supplies independently verified identity and saved snapshots.
// No result authorizes login or movement. Only a separate offline position can advance; the saved location never changes.
class ModernWorldCandidateState
{
public:
    explicit ModernWorldCandidateState(WorldIdentity const& identity) noexcept : _identity(identity) {}

    std::optional<std::array<std::uint8_t, 24>> Initialize(PlayerLoginRequest const& request,
        ModernCharacterLocation const& location, std::optional<WorldEntryLocalGeometry> const& evidence,
        std::uint32_t reason) noexcept;

    bool SelectMover(WorldIdentity const& identity, ModernCharacterLocation const& current,
        std::span<std::uint8_t const> payload) noexcept;

    MovementObservation Observe(WorldIdentity const& identity, ModernCharacterLocation const& current,
        std::span<std::uint8_t const> payload) noexcept;

    // A valid pending observation may advance only the separate experimental local position once.
    LocalMovementAssessment ApplyLocalMovement(WorldIdentity const& identity, ModernCharacterLocation const& current,
        std::optional<LocalMovementEvidence> const& evidence) noexcept;
    std::optional<WorldPosition> LocalPosition(WorldIdentity const& identity,
        ModernCharacterLocation const& current) const noexcept;

    // No result authorizes visibility, rendering or spawn. Nullopt rejects the entire malformed batch;
    // results otherwise correspond to input order, with explicitly unresolved evidence.
    std::optional<std::vector<LocalEntityAssessment>> AssessEntities(WorldIdentity const& identity,
        ModernCharacterLocation const& current, LocalEntityBatch const& batch) const;

private:
    struct Sequence
    {
        std::uint32_t Time, Index;
    };

    bool ScopeMatches(WorldIdentity const& identity, ModernCharacterLocation const& current) const noexcept;

    WorldIdentity _identity;
    std::optional<ModernCharacterLocation> _location;
    std::optional<LocalEntityTile> _tile;
    std::optional<WorldPosition> _localPosition;
    std::optional<MovementCandidate> _pending;
    bool _hasAdvanced = false;
    bool _moverSelected = false;
    std::optional<Sequence> _last;
};
}

#endif
