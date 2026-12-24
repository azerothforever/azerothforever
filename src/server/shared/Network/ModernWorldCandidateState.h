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

// Offline candidate state only. The caller supplies independently verified identity and saved snapshots.
// No result authorizes login or movement; this class never changes or persists a location.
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

private:
    struct Sequence
    {
        std::uint32_t Time, Index;
    };

    bool ScopeMatches(WorldIdentity const& identity, ModernCharacterLocation const& current) const noexcept;

    WorldIdentity _identity;
    std::optional<ModernCharacterLocation> _location;
    bool _moverSelected = false;
    std::optional<Sequence> _last;
};
}

#endif
