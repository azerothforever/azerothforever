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

WorldEntryAssessment AssessWorldEntryLocalGeometry(WorldIdentity const& identity, PlayerLoginRequest const& request,
    ModernCharacterLocation const& location, std::optional<WorldEntryLocalGeometry> const& evidence) noexcept
{
    using Result = WorldEntryAssessment;
    Result terrain = AssessWorldEntryCandidate(identity, request, location,
        evidence ? std::optional{evidence->Terrain} : std::nullopt);
    if (terrain != Result::CandidateGeometryMatch && terrain != Result::HeightMismatch)
        return terrain;

    auto const& e = *evidence;
    if (e.Location.Identity != location.Identity || e.Location.Guid != location.Guid ||
        e.Location.Map != location.Map || e.Location.Position != location.Position ||
        e.Location.Revision != location.Revision || !e.VerticalLos)
        return Result::EvidenceMismatch;

    auto const& p = location.Position;
    float support = p.Z;
    if (e.SourceWmo || e.NativeWmo)
    {
        if (!e.SourceWmo || !e.NativeWmo || !e.StaticHit || terrain != Result::HeightMismatch)
            return Result::EvidenceMismatch;

        auto const& source = *e.SourceWmo;
        auto const& native = *e.NativeWmo;
        // Only the independently verified underground candidate is supported at present.
        if (identity.Build != 71619 || location.Map != 0 || e.Terrain.TileX != 28 || e.Terrain.TileY != 28 ||
            e.Terrain.Wdt != 775971 || e.Terrain.Root != 777127 ||
            p.X != 1676.7099609375f || p.Y != 1678.31005859375f || p.Z != 121.66999816894531f ||
            source.Parent != 85944 || source.Root != 712 || source.Group != 1490 ||
            source.Parent != native.Parent || source.Root != native.Root || source.Group != native.Group ||
            !std::isfinite(source.Floor) || !std::isfinite(source.Ceiling) ||
            !std::isfinite(native.Floor) || !std::isfinite(native.Ceiling) ||
            std::abs(double(source.Floor) - native.Floor) > 0.01 ||
            std::abs(double(source.Ceiling) - native.Ceiling) > 0.01 ||
            double(native.Ceiling) - native.Floor <= 2.0 ||
            native.Ceiling >= e.Terrain.Native.Height || source.Ceiling >= e.Terrain.Source.Height)
            return Result::EvidenceMismatch;

        if (std::abs(double(p.Z) - native.Floor) > 1.0 || double(native.Ceiling) - p.Z <= 2.0)
            return Result::HeightMismatch;

        support = native.Floor;
    }
    else if (e.StaticHit || terrain != Result::CandidateGeometryMatch)
        return terrain == Result::HeightMismatch ? terrain : Result::EvidenceMismatch;

    if (!e.Navigation)
        return Result::NavigationUnavailable;

    auto const& nav = *e.Navigation;
    if (!nav.Ground || !std::isfinite(nav.X) || !std::isfinite(nav.Y) || !std::isfinite(nav.Z) ||
        !std::isfinite(nav.Distance) || nav.Distance < 0 || nav.Distance > 2.0 ||
        std::abs(std::hypot(double(nav.X) - p.X, double(nav.Y) - p.Y, double(nav.Z) - support) -
            nav.Distance) > 0.01 || std::abs(double(nav.Z) - support) > 1.5 ||
        (e.NativeWmo && nav.Z >= e.NativeWmo->Ceiling))
        return Result::EvidenceMismatch;

    return Result::CandidateLocalGeometryMatch;
}
}
