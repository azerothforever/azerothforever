/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldEntryCandidate.h"
#include <charconv>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>

using namespace Forever::World;

namespace
{
constexpr WorldIdentity Identity{101, 201, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57};
constexpr ModernGuid Guid{1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12};
constexpr PlayerLoginRequest Request{Guid, 100.0f, false};
constexpr ModernCharacterLocation Location{Identity, Guid, 0, {-8949.95f, -132.493f, 83.5312f, 0}, 7};
constexpr WorldEntryTerrainEvidence Evidence{71619, 0, 32, 48, 123, 456, Location.Position.X, Location.Position.Y,
    {83.5309f, 9, false}, {83.5310f, 9, false}};

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

char const* Name(WorldEntryAssessment result)
{
    switch (result)
    {
        case WorldEntryAssessment::InvalidScope: return "invalid_scope";
        case WorldEntryAssessment::InvalidRequest: return "invalid_request";
        case WorldEntryAssessment::InvalidPosition: return "invalid_position";
        case WorldEntryAssessment::EvidenceUnavailable: return "evidence_unavailable";
        case WorldEntryAssessment::EvidenceMismatch: return "evidence_mismatch";
        case WorldEntryAssessment::HeightMismatch: return "height_mismatch";
        case WorldEntryAssessment::CandidateGeometryMatch: return "candidate_geometry_match";
    }
    throw std::runtime_error("unknown assessment");
}

void Tests()
{
    using R = WorldEntryAssessment;
    Check(AssessWorldEntryCandidate(Identity, Request, Location, Evidence) == R::CandidateGeometryMatch, "valid point");
    Check(AssessWorldEntryCandidate(Identity, Request, Location, {}) == R::EvidenceUnavailable, "missing evidence");

    auto owner = Identity;
    owner.BnetAccount++;
    Check(AssessWorldEntryCandidate(owner, Request, Location, Evidence) == R::InvalidScope, "other Bnet");
    owner = Identity; owner.GameAccount++;
    Check(AssessWorldEntryCandidate(owner, Request, Location, Evidence) == R::InvalidScope, "other game");
    owner = Identity; owner.RealmAddress++;
    Check(AssessWorldEntryCandidate(owner, Request, Location, Evidence) == R::InvalidScope, "other realm");
    owner = Identity; owner.GameRegion++;
    Check(AssessWorldEntryCandidate(owner, Request, Location, Evidence) == R::InvalidScope, "other region");
    owner = Identity; owner.ClientType = 0x576F5743;
    Check(AssessWorldEntryCandidate(owner, Request, Location, Evidence) == R::InvalidScope, "other client variant");
    owner = Identity; owner.Build = 71542;
    Check(AssessWorldEntryCandidate(owner, Request, Location, Evidence) == R::InvalidScope, "other build");
    auto req = Request;
    req.Guid[0]++;
    Check(AssessWorldEntryCandidate(Identity, req, Location, Evidence) == R::InvalidScope, "other GUID");
    req = Request; req.Guid = {};
    Check(AssessWorldEntryCandidate(Identity, req, Location, Evidence) == R::InvalidScope, "empty GUID");
    req = Request; req.Rpe = true;
    Check(AssessWorldEntryCandidate(Identity, req, Location, Evidence) == R::InvalidRequest, "RPE");
    req = Request; req.FarClip = std::numeric_limits<float>::quiet_NaN();
    Check(AssessWorldEntryCandidate(Identity, req, Location, Evidence) == R::InvalidRequest, "nonfinite far clip");

    auto pos = Location;
    pos.Revision = 0;
    Check(AssessWorldEntryCandidate(Identity, Request, pos, Evidence) == R::InvalidPosition, "revision zero");
    pos = Location; pos.Map = -1;
    Check(AssessWorldEntryCandidate(Identity, Request, pos, Evidence) == R::InvalidPosition, "negative map");
    pos = Location; pos.Position.X = 999999;
    Check(AssessWorldEntryCandidate(Identity, Request, pos, Evidence) == R::InvalidPosition, "outside grid");
    pos = Location; pos.Position.Orientation = std::numeric_limits<float>::infinity();
    Check(AssessWorldEntryCandidate(Identity, Request, pos, Evidence) == R::InvalidPosition, "nonfinite position");
    pos = Location; pos.Position.Z += 2.0f;
    Check(AssessWorldEntryCandidate(Identity, Request, pos, Evidence) == R::HeightMismatch, "saved height mismatch");

    auto e = Evidence;
    auto mismatch = [&](WorldEntryTerrainEvidence const& bad)
    {
        Check(AssessWorldEntryCandidate(Identity, Request, Location, bad) == R::EvidenceMismatch, "bad evidence accepted");
    };
    e.Build--; mismatch(e);
    e = Evidence; e.Map++; mismatch(e);
    e = Evidence; e.TileX++; mismatch(e);
    e = Evidence; e.TileY++; mismatch(e);
    e = Evidence; e.Root = 0; mismatch(e);
    e = Evidence; e.Wdt = 0; mismatch(e);
    e = Evidence; e.X += 0.01f; mismatch(e);
    e = Evidence; e.Y += 0.01f; mismatch(e);
    e = Evidence; e.Source.Hole = true; mismatch(e);
    e = Evidence; e.Native.Hole = true; mismatch(e);
    e = Evidence; e.Native.Area++; mismatch(e);
    e = Evidence; e.Native.Height += 0.1f; mismatch(e);
    e = Evidence; e.Native.Height = -100000.0f; mismatch(e);
    e = Evidence; e.Source.Height = std::numeric_limits<float>::quiet_NaN(); mismatch(e);
    e = Evidence; e.Native.Height = std::numeric_limits<float>::infinity(); mismatch(e);
}

template<class T>
T Parse(std::string_view text)
{
    T value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        throw std::runtime_error("invalid point argument");

    return value;
}

bool Hole(std::string_view text)
{
    Check(text == "0" || text == "1", "invalid hole argument");
    return text == "1";
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc == 1)
            Tests();
        else
        {
            Check((argc == 7 || argc == 17) && std::string_view(argv[1]) == "--point", "wrong point arguments");
            ModernCharacterLocation point{Identity, Guid, Parse<std::int32_t>(argv[2]),
                {Parse<float>(argv[3]), Parse<float>(argv[4]), Parse<float>(argv[5]), Parse<float>(argv[6])}, 7};
            std::optional<WorldEntryTerrainEvidence> evidence;
            if (argc == 17)
                evidence = WorldEntryTerrainEvidence{71619, point.Map, Parse<std::uint16_t>(argv[7]),
                    Parse<std::uint16_t>(argv[8]), Parse<std::uint32_t>(argv[9]), Parse<std::uint32_t>(argv[10]),
                    point.Position.X, point.Position.Y,
                    {Parse<float>(argv[11]), Parse<std::uint32_t>(argv[12]), Hole(argv[13])},
                    {Parse<float>(argv[14]), Parse<std::uint32_t>(argv[15]), Hole(argv[16])}};

            std::cout << Name(AssessWorldEntryCandidate(Identity, Request, point, evidence)) << '\n';
        }
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
