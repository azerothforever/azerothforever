/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldEntryCandidate.h"
#include <cmath>

namespace Forever::World
{
WorldEntryAssessment AssessWorldEntryCandidate(WorldIdentity const& identity, PlayerLoginRequest const& request,
    ModernCharacterLocation const& location, std::optional<WorldEntryTerrainEvidence> const& evidence) noexcept
{
    using Result = WorldEntryAssessment;
    if (!ValidWorldIdentity(identity) || identity != location.Identity || !request.Guid.back() ||
        request.Guid != location.Guid)
        return Result::InvalidScope;

    if (request.Rpe || !std::isfinite(request.FarClip) || request.FarClip < 0)
        return Result::InvalidRequest;

    WorldPosition const& p = location.Position;
    if (!location.Revision || location.Map < 0 || !std::isfinite(p.X) || !std::isfinite(p.Y) ||
        !std::isfinite(p.Z) || !std::isfinite(p.Orientation))
        return Result::InvalidPosition;

    // The source WDT axes are transposed relative to world X/Y.
    constexpr double TileSize = 533.33333;
    double tx = std::floor(32.0 - double(p.Y) / TileSize);
    double ty = std::floor(32.0 - double(p.X) / TileSize);
    if (tx < 0 || tx >= 64 || ty < 0 || ty >= 64)
        return Result::InvalidPosition;

    if (!evidence)
        return Result::EvidenceUnavailable;

    auto const& e = *evidence;
    if (e.Build != identity.Build || e.Map != location.Map || e.TileX != tx || e.TileY != ty ||
        !e.Wdt || !e.Root || e.X != p.X || e.Y != p.Y || e.Source.Hole || e.Native.Hole ||
        e.Source.Area > 65535 || e.Native.Area != e.Source.Area ||
        !std::isfinite(e.Source.Height) || !std::isfinite(e.Native.Height) || e.Native.Height == -100000.0f ||
        std::abs(double(e.Source.Height) - double(e.Native.Height)) >= 0.05)
        return Result::EvidenceMismatch;

    if (std::abs(double(p.Z) - double(e.Source.Height)) > 1.0)
        return Result::HeightMismatch;

    return Result::CandidateGeometryMatch;
}
}
