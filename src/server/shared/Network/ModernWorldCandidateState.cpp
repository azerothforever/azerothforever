/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldCandidateState.h"
#include <cmath>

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
        _location = location;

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
}
