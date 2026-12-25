/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldCandidateState.h"
#include <cmath>
#include <set>
#include <utility>

namespace Forever::World
{
std::optional<std::array<std::uint8_t, 24>> ModernWorldCandidateState::Initialize(PlayerLoginRequest const& request,
    ModernCharacterLocation const& location, std::optional<WorldEntryLocalGeometry> const& evidence,
    std::uint32_t reason) noexcept
{
    if (_location || AssessWorldEntryLocalGeometry(_identity, request, location, evidence) !=
        WorldEntryAssessment::CandidateLocalGeometryMatch)
        return {};

    auto bytes = EncodeWorldInitialization({location.Map, location.Position, reason});
    if (bytes)
    {
        _location = location;
        _localPosition = location.Position;
        auto const& tile = evidence->Terrain;
        _tile = LocalEntityTile{tile.Build, tile.Map, tile.TileX, tile.TileY, tile.Wdt, tile.Root};
    }

    return bytes;
}

bool ModernWorldCandidateState::ScopeMatches(WorldIdentity const& identity,
    ModernCharacterLocation const& current) const noexcept
{
    return _location && identity == _identity && current == *_location;
}

bool ModernWorldCandidateState::SelectMover(WorldIdentity const& identity, ModernCharacterLocation const& current,
    std::span<std::uint8_t const> payload) noexcept
{
    if (_moverSelected || !ScopeMatches(identity, current))
        return false;

    auto guid = DecodeActiveMover(payload);
    if (!guid || *guid != _location->Guid)
        return false;

    _moverSelected = true;
    return true;
}

MovementObservation ModernWorldCandidateState::Observe(WorldIdentity const& identity,
    ModernCharacterLocation const& current, std::span<std::uint8_t const> payload) noexcept
{
    using Result = MovementObservation;
    if (!_moverSelected)
        return Result::NotReady;

    if (!ScopeMatches(identity, current))
        return Result::InvalidScope;

    auto move = DecodeMovementCandidate(payload);
    if (!move)
        return Result::InvalidPayload;

    if (move->Guid != _location->Guid)
        return Result::InvalidScope;

    // Same transposed WDT grid bounds as the entry candidate; no inferred gameplay speed or Z bounds.
    constexpr double TileSize = 533.33333;
    double tx = std::floor(32.0 - double(move->Position.Y) / TileSize);
    double ty = std::floor(32.0 - double(move->Position.X) / TileSize);
    if (tx < 0 || tx >= 64 || ty < 0 || ty >= 64)
        return Result::InvalidPosition;

    // Unknown rollover semantics: fail closed rather than treating a wrapped value as fresh.
    if (_last && (move->Time <= _last->Time || move->MoveIndex <= _last->Index))
        return Result::NonIncreasingSequence;

    _last = Sequence{move->Time, move->MoveIndex};
    if (move->Position == *_localPosition)
    {
        _pending.reset();
        return Result::StationaryObservation;
    }

    _pending = *move;
    return Result::PositionNeedsEvidence;
}

namespace
{
bool TileMatches(WorldPosition const& p, LocalEntityTile const& tile)
{
    constexpr double TileSize = 533.33333;
    return std::floor(32.0 - double(p.Y) / TileSize) == tile.TileX &&
        std::floor(32.0 - double(p.X) / TileSize) == tile.TileY;
}

bool TerrainMatches(WorldEntryTerrainEvidence const& value, LocalEntityTile const& tile, WorldPosition const& p)
{
    return LocalEntityTile{value.Build, value.Map, value.TileX, value.TileY, value.Wdt, value.Root} == tile &&
        value.X == p.X && value.Y == p.Y && !value.Source.Hole && !value.Native.Hole &&
        value.Source.Area <= 65535 && value.Native.Area == value.Source.Area &&
        std::isfinite(value.Source.Height) && std::isfinite(value.Native.Height) && value.Native.Height != -100000.0f &&
        std::abs(double(value.Source.Height) - value.Native.Height) < .05;
}

bool WmoMatches(WorldEntryWmoSupport const& source, WorldEntryWmoSupport const& native,
    WorldEntryTerrainEvidence const& terrain, WorldPosition const& p)
{
    return source.Parent == 85944 && source.Root == 712 && source.Group == 1490 &&
        source.Parent == native.Parent && source.Root == native.Root && source.Group == native.Group &&
        std::isfinite(source.Floor) && std::isfinite(source.Ceiling) &&
        std::isfinite(native.Floor) && std::isfinite(native.Ceiling) &&
        std::abs(double(source.Floor) - native.Floor) <= .01 &&
        std::abs(double(source.Ceiling) - native.Ceiling) <= .01 &&
        std::abs(double(p.Z) - source.Floor) <= 1.0 && std::abs(double(p.Z) - native.Floor) <= 1.0 &&
        double(source.Ceiling) - source.Floor > 2.0 && double(native.Ceiling) - native.Floor > 2.0 &&
        double(source.Ceiling) - p.Z > 2.0 && double(native.Ceiling) - p.Z > 2.0 &&
        source.Ceiling < terrain.Source.Height && native.Ceiling < terrain.Native.Height;
}

bool ProjectionMatches(WorldEntryGroundProjection const& nav, LocalEntityTile const& tile,
    WorldPosition const& p, float ground)
{
    return nav.Ground && std::isfinite(nav.X) && std::isfinite(nav.Y) && std::isfinite(nav.Z) &&
        std::isfinite(nav.Distance) && nav.Distance >= 0 && nav.Distance <= 2.0f &&
        TileMatches({nav.X, nav.Y, nav.Z, 0}, tile) &&
        std::abs(std::hypot(double(nav.X) - p.X, double(nav.Y) - p.Y, double(nav.Z) - p.Z) - nav.Distance) <= .01 &&
        std::abs(double(nav.Z) - ground) <= 1.5;
}
}

std::optional<WorldPosition> ModernWorldCandidateState::LocalPosition(WorldIdentity const& identity,
    ModernCharacterLocation const& current) const noexcept
{
    return ScopeMatches(identity, current) ? _localPosition : std::nullopt;
}

LocalMovementAssessment ModernWorldCandidateState::ApplyLocalMovement(WorldIdentity const& identity,
    ModernCharacterLocation const& current, std::optional<LocalMovementEvidence> const& evidence) noexcept
{
    using Result = LocalMovementAssessment;
    if (!_moverSelected || !_localPosition || !_tile)
        return Result::NotReady;

    if (!ScopeMatches(identity, current) || identity.Build != 71619)
        return Result::InvalidScope;

    if (!_pending)
        return Result::NoPendingObservation;

    auto const& pending = *_pending;
    // Only the already tested basic flag subset, with no fall section or pitch, is in this offline experiment.
    if (pending.Fall || (pending.Flags & ~0x80000001ULL) || pending.Pitch != 0)
        return Result::UnsupportedObservation;

    auto const& from = *_localPosition;
    auto const& to = pending.Position;
    double horizontal = std::hypot(double(to.X) - from.X, double(to.Y) - from.Y);
    if (horizontal <= 0 || horizontal > 5 || std::abs(double(to.Z) - from.Z) > 2 ||
        std::abs(from.Z) > 20000.0f || std::abs(to.Z) > 20000.0f ||
        !TileMatches(from, *_tile) || !TileMatches(to, *_tile))
        return Result::OutsideBound;

    if (!evidence)
        return Result::EvidenceUnavailable;

    auto const& e = *evidence;
    if (e.SavedLocation != current || e.Tile != *_tile || e.From != from || e.To != to ||
        e.Time != pending.Time || e.MoveIndex != pending.MoveIndex ||
        e.Static > StaticRayStatus::Blocked || e.Ground > GroundRayStatus::Crossing)
        return Result::EvidenceMismatch;

    if (e.Static == StaticRayStatus::Blocked || e.Ground == GroundRayStatus::Crossing)
        return Result::LocalObstruction;

    if (e.Static != StaticRayStatus::Clear || e.Ground == GroundRayStatus::Unknown || !e.CompletePath ||
        (e.Ground == GroundRayStatus::Below && !e.Wmo))
        return Result::EvidenceUnavailable;

    if (!TerrainMatches(e.FromTerrain, e.Tile, from) || !TerrainMatches(e.ToTerrain, e.Tile, to))
        return Result::EvidenceMismatch;

    float fromSupport = e.FromTerrain.Native.Height;
    float toSupport = e.ToTerrain.Native.Height;
    if (e.Ground == GroundRayStatus::Below)
    {
        auto const& wmo = *e.Wmo;
        // Bound the underground experiment to the independently measured start and target only.
        if (_hasAdvanced || e.Tile != LocalEntityTile{71619, 0, 28, 28, 775971, 777127} ||
            from != current.Position || from.X != 1676.7099609375f || from.Y != 1678.31005859375f ||
            from.Z != 121.66999816894531f || to.X != from.X - 4.0f || to.Y != from.Y + 3.0f ||
            !wmo.FromVerticalLos || !wmo.ToVerticalLos ||
            !WmoMatches(wmo.FromSource, wmo.FromNative, e.FromTerrain, from) ||
            !WmoMatches(wmo.ToSource, wmo.ToNative, e.ToTerrain, to) ||
            e.FromProjection.Z >= wmo.FromNative.Ceiling || e.ToProjection.Z >= wmo.ToNative.Ceiling)
            return Result::EvidenceMismatch;

        fromSupport = wmo.FromNative.Floor;
        toSupport = wmo.ToNative.Floor;
    }
    else if (e.Wmo || std::abs(double(from.Z) - e.FromTerrain.Source.Height) > 1.0 ||
        std::abs(double(to.Z) - e.ToTerrain.Source.Height) > 1.0)
        return Result::EvidenceMismatch;

    if (!ProjectionMatches(e.FromProjection, e.Tile, from, fromSupport) ||
        !ProjectionMatches(e.ToProjection, e.Tile, to, toSupport))
        return Result::EvidenceMismatch;

    auto const& a = e.FromProjection;
    auto const& b = e.ToProjection;
    double direct = std::hypot(double(b.X) - a.X, double(b.Y) - a.Y, double(b.Z) - a.Z);
    if (!e.PathPolygons || e.PathPolygons > 256 || e.PathPoints < 2 || e.PathPoints > 256 ||
        !std::isfinite(e.PathLength) || e.PathLength <= 0 || e.PathLength > 10 ||
        double(e.PathLength) + .01 < direct)
        return Result::EvidenceMismatch;

    _localPosition = to;
    _hasAdvanced = true;
    _pending.reset();
    return Result::CandidatePositionAdvanced;
}
std::optional<std::vector<LocalEntityAssessment>> ModernWorldCandidateState::AssessEntities(
    WorldIdentity const& identity, ModernCharacterLocation const& current, LocalEntityBatch const& batch) const
{
    using Result = LocalEntityAssessment;
    if (!_moverSelected || _hasAdvanced || !ScopeMatches(identity, current) || batch.Origin != current ||
        !_tile || batch.Tile != *_tile || identity.Build != 71619 || std::abs(current.Position.Z) > 20000.0f ||
        batch.Candidates.size() > 512)
        return {};

    std::set<std::pair<LocalEntityKind, std::uint32_t>> seen;
    std::vector<Result> results;
    results.reserve(batch.Candidates.size());
    for (auto const& candidate : batch.Candidates)
    {
        auto const& entity = candidate.Entity;
        auto const& p = entity.Position;
        auto const& start = current.Position;
        if ((entity.Kind != LocalEntityKind::Creature && entity.Kind != LocalEntityKind::GameObject) ||
            !entity.LegacyGuid || entity.Map != current.Map || !std::isfinite(p.X) || !std::isfinite(p.Y) ||
            !std::isfinite(p.Z) || std::abs(p.Z) > 20000.0f || !std::isfinite(p.Orientation) ||
            !seen.emplace(entity.Kind, entity.LegacyGuid).second)
            return {};

        if (!TileMatches(p, *_tile) ||
            std::hypot(double(p.X) - start.X, double(p.Y) - start.Y, double(p.Z) - start.Z) > 60.0)
            return {};

        if (!candidate.Evidence)
        {
            results.push_back(Result::EvidenceUnavailable);
            continue;
        }

        auto const& e = *candidate.Evidence;
        if (e.Origin != batch.Origin || e.Tile != batch.Tile || e.Entity != entity ||
            e.Static > StaticRayStatus::Blocked || e.Ground > GroundRayStatus::Crossing ||
            e.Header > DisplayHeaderStatus::NotFound || (e.FileDataId && !e.DisplayId) ||
            (e.Header != DisplayHeaderStatus::Unknown && !e.FileDataId) ||
            (entity.Kind == LocalEntityKind::Creature && e.Header == DisplayHeaderStatus::Wmo17))
            return {};

        if (e.Static == StaticRayStatus::Blocked || e.Ground == GroundRayStatus::Crossing)
            results.push_back(Result::LocalObstruction);
        else if (e.Static == StaticRayStatus::Unknown || e.Ground == GroundRayStatus::Unknown)
            results.push_back(Result::EvidenceUnavailable);
        else if (e.Ground == GroundRayStatus::Below)
            results.push_back(Result::BelowTerrainNeedsSupport);
        else if (e.Header != DisplayHeaderStatus::Md21 && e.Header != DisplayHeaderStatus::Wmo17)
            results.push_back(Result::DisplayUnresolved);
        else
            results.push_back(Result::CandidateLocalEvidenceMatch);
    }

    return results;
}
}
