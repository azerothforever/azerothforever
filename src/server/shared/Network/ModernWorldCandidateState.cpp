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
    return move->Position == _location->Position ? Result::StationaryObservation : Result::PositionNeedsEvidence;
}

std::optional<std::vector<LocalEntityAssessment>> ModernWorldCandidateState::AssessEntities(
    WorldIdentity const& identity, ModernCharacterLocation const& current, LocalEntityBatch const& batch) const
{
    using Result = LocalEntityAssessment;
    if (!_moverSelected || !ScopeMatches(identity, current) || batch.Origin != current ||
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

        constexpr double TileSize = 533.33333;
        if (std::floor(32.0 - double(p.Y) / TileSize) != _tile->TileX ||
            std::floor(32.0 - double(p.X) / TileSize) != _tile->TileY ||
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
