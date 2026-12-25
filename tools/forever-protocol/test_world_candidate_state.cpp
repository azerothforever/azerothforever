/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldCandidateState.h"
#include "WorldEntryFixture.h"
#include <array>
#include <bit>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace Forever::World;

namespace
{
constexpr WorldIdentity Identity{101, 201, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57};
constexpr ModernGuid Guid{0x12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x78};
constexpr PlayerLoginRequest Request{Guid, 100.0f, false};
constexpr ModernCharacterLocation Location{Identity, Guid, 1, {1.25f, -2.5f, 3.75f, 0.5f}, 7};
constexpr WorldEntryTerrainEvidence Terrain{71619, 1, 32, 31, 123, 456, 1.25f, -2.5f,
    {3.75f, 9, false}, {3.75f, 9, false}};
constexpr WorldEntryLocalGeometry Evidence{Location, Terrain, false, true, {}, {},
    WorldEntryGroundProjection{1.25f, -2.5f, 3.75f, 0.0f, true}};
constexpr std::array<std::uint8_t, 4> Mover{0x01, 0x80, 0x12, 0x78};

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void Put(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// Independent fixture for the already tested 54-byte basic candidate format.
std::vector<std::uint8_t> Movement(std::uint32_t time, std::uint32_t index, WorldPosition p = Location.Position)
{
    std::vector<std::uint8_t> bytes(54);
    for (std::size_t i = 0; i < Mover.size(); ++i)
        bytes[i] = Mover[i];

    Put(bytes, 4, 0x80000001);
    Put(bytes, 12, time);
    Put(bytes, 16, std::bit_cast<std::uint32_t>(p.X));
    Put(bytes, 20, std::bit_cast<std::uint32_t>(p.Y));
    Put(bytes, 24, std::bit_cast<std::uint32_t>(p.Z));
    Put(bytes, 28, std::bit_cast<std::uint32_t>(p.Orientation));
    Put(bytes, 44, index);
    Put(bytes, 48, std::bit_cast<std::uint32_t>(1.0f));
    return bytes;
}

void EntityTests()
{
    using R = LocalEntityAssessment;
    ModernWorldCandidateState state(Identity);
    LocalEntitySnapshot entity{LocalEntityKind::Creature, 100, Location.Map, {2.25f, -3.5f, 4.75f, 1.0f}};
    LocalEntityTile tile{71619, 1, 32, 31, 123, 456};
    LocalEntityEvidence local{Location, tile, entity, StaticRayStatus::Clear, GroundRayStatus::Above, 10, 20,
        DisplayHeaderStatus::Md21};
    std::vector<LocalEntityCandidate> candidates{{entity, local}};
    LocalEntityBatch batch{Location, tile, candidates};

    Check(!state.AssessEntities(Identity, Location, batch), "uninitialized entity batch");
    Check(state.Initialize(Request, Location, Evidence, 17).has_value(), "entity initialization");
    Check(!state.AssessEntities(Identity, Location, batch), "entity batch before mover");
    Check(state.SelectMover(Identity, Location, Mover), "entity mover");

    auto assess = [&] { return state.AssessEntities(Identity, Location, batch); };
    auto expect = [&](R result, char const* message)
    {
        auto found = assess();
        Check(found && found->size() == 1 && found->front() == result, message);
    };
    expect(R::CandidateLocalEvidenceMatch, "local candidate match");
    auto stale = Location;
    stale.Revision++;
    Check(!state.AssessEntities(Identity, stale, batch), "stale current location");
    batch.Origin = stale;
    Check(!assess(), "stale batch origin");
    batch.Origin = Location;
    auto other = Identity;
    other.GameAccount++;
    Check(!state.AssessEntities(other, Location, batch), "foreign entity scope");
    batch.Tile.Root++;
    Check(!assess(), "wrong root");
    batch.Tile.Root--;
    batch.Tile.Wdt++;
    Check(!assess(), "wrong WDT");
    batch.Tile.Wdt--;
    batch.Tile.TileX++;
    Check(!assess(), "wrong tile");
    batch.Tile.TileX--;
    batch.Tile.Build--;
    Check(!assess(), "wrong build");
    batch.Tile.Build++;

    auto& row = candidates.front();
    row.Evidence.reset();
    expect(R::EvidenceUnavailable, "missing entity evidence");
    row.Evidence = local;
    row.Evidence->Origin.Revision++;
    Check(!assess(), "wrong evidence origin revision");
    row.Evidence = local;
    row.Evidence->Tile.Root++;
    Check(!assess(), "wrong evidence root");
    row.Evidence = local;
    row.Evidence->Entity.LegacyGuid++;
    Check(!assess(), "wrong evidence GUID");
    row.Evidence = local;
    row.Evidence->Entity.Position.X++;
    Check(!assess(), "wrong evidence position");
    row.Evidence = local;

    row.Evidence->Ground = GroundRayStatus::Crossing;
    expect(R::LocalObstruction, "ground crossing");
    row.Evidence->Ground = GroundRayStatus::Unknown;
    expect(R::EvidenceUnavailable, "unknown ground");
    row.Evidence->Static = StaticRayStatus::Blocked;
    expect(R::LocalObstruction, "static obstruction despite unknown ground");
    row.Evidence->Static = StaticRayStatus::Clear;
    row.Evidence->Ground = GroundRayStatus::Below;
    expect(R::BelowTerrainNeedsSupport, "below terrain requires support");
    row.Evidence->Static = StaticRayStatus::Unknown;
    expect(R::EvidenceUnavailable, "unknown static below");
    row.Evidence = local;
    for (auto header : {DisplayHeaderStatus::Encrypted, DisplayHeaderStatus::NotFound, DisplayHeaderStatus::Unknown})
    {
        row.Evidence->Header = header;
        expect(R::DisplayUnresolved, "unresolved display");
    }
    row.Evidence = local;
    row.Evidence->FileDataId = 0;
    Check(!assess(), "file id required");
    row.Evidence = local;
    row.Evidence->DisplayId = 0;
    Check(!assess(), "display id required");
    row.Evidence = local;
    row.Evidence->Header = DisplayHeaderStatus::Wmo17;
    Check(!assess(), "unexpected creature WMO header");
    row.Evidence = local;
    row.Evidence->Ground = static_cast<GroundRayStatus>(255);
    Check(!assess(), "unknown enum");
    row.Evidence = local;

    row.Entity.Position.Z = std::numeric_limits<float>::quiet_NaN();
    Check(!assess(), "nonfinite entity");
    row.Entity = entity;
    row.Entity.Position.Z += 61;
    Check(!assess(), "entity outside radius");
    row.Entity = entity;
    row.Entity.Position.X = -1;
    Check(!assess(), "entity outside tile");
    row.Entity = entity;
    row.Entity.Map++;
    Check(!assess(), "entity outside map");
    row.Entity = entity;
    row.Entity.LegacyGuid = 0;
    Check(!assess(), "zero legacy guid");
    row.Entity = entity;

    candidates.push_back(candidates.front());
    batch.Candidates = candidates;
    Check(!assess(), "duplicate entity");
    candidates.back().Entity.Kind = LocalEntityKind::GameObject;
    candidates.back().Evidence->Entity = candidates.back().Entity;
    candidates.back().Evidence->Header = DisplayHeaderStatus::Wmo17;
    auto both = assess();
    Check(both && both->size() == 2 && both->front() == R::CandidateLocalEvidenceMatch &&
        both->back() == R::CandidateLocalEvidenceMatch, "distinct kinds");
    candidates.resize(512, candidates.front());
    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        candidates[i].Entity = {LocalEntityKind::Creature, static_cast<std::uint32_t>(i + 1), Location.Map,
            {Location.Position.X, Location.Position.Y, Location.Position.Z + 60.0f, 1.0f}};
        candidates[i].Evidence.reset();
    }
    batch.Candidates = candidates;
    auto limit = assess();
    Check(limit && limit->size() == 512 && limit->back() == R::EvidenceUnavailable, "valid batch at bounds");
    candidates.resize(513, candidates.front());
    batch.Candidates = candidates;
    Check(!assess(), "oversized entity batch");
    candidates.clear();
    batch.Candidates = candidates;
    auto empty = assess();
    Check(empty && empty->empty(), "empty batch");
    Check(state.Observe(Identity, Location, Movement(0, 0)) == MovementObservation::StationaryObservation,
        "entity assessments do not mutate movement");
}
LocalMovementEvidence WalkEvidence(WorldPosition from, WorldPosition to, std::uint32_t time, std::uint32_t index)
{
    auto a = Terrain;
    a.X = from.X;
    a.Y = from.Y;
    a.Source.Height = a.Native.Height = from.Z;
    auto b = a;
    b.X = to.X;
    b.Y = to.Y;
    b.Source.Height = b.Native.Height = to.Z;
    return {Location, {71619, 1, 32, 31, 123, 456}, from, to, time, index, a, b,
        {from.X, from.Y, from.Z, 0, true}, {to.X, to.Y, to.Z, 0, true},
        StaticRayStatus::Clear, GroundRayStatus::Above, true, 1, 2, 5.0f};
}

void MovementEvidenceTests()
{
    using R = LocalMovementAssessment;
    using O = MovementObservation;
    ModernWorldCandidateState state(Identity);
    auto target = Location.Position;
    target.X += 3;
    target.Y -= 4;
    auto valid = WalkEvidence(Location.Position, target, 1, 1);
    Check(!state.LocalPosition(Identity, Location), "uninitialized local position");
    Check(state.ApplyLocalMovement(Identity, Location, valid) == R::NotReady, "early advance");
    Check(state.Initialize(Request, Location, Evidence, 17).has_value(), "move evidence initialization");
    Check(state.LocalPosition(Identity, Location) == Location.Position, "initial candidate position");
    Check(state.SelectMover(Identity, Location, Mover), "move evidence mover");
    Check(state.ApplyLocalMovement(Identity, Location, valid) == R::NoPendingObservation, "no observation");
    LocalEntityBatch empty{Location, valid.Tile, {}};
    Check(state.AssessEntities(Identity, Location, empty).has_value(), "prior entity scope");
    Check(state.Observe(Identity, Location, Movement(1, 1, target)) == O::PositionNeedsEvidence, "pending move");

    auto apply = [&](std::optional<LocalMovementEvidence> const& e) { return state.ApplyLocalMovement(Identity, Location, e); };
    Check(apply({}) == R::EvidenceUnavailable, "missing move evidence");
    auto stale = Location;
    stale.Revision++;
    Check(state.ApplyLocalMovement(Identity, stale, valid) == R::InvalidScope, "stale saved revision");
    Check(!state.LocalPosition(Identity, stale), "stale position query");
    auto wrongOwner = Identity;
    wrongOwner.GameAccount++;
    Check(state.ApplyLocalMovement(wrongOwner, Location, valid) == R::InvalidScope, "foreign movement evidence");
    auto bad = valid;
    bad.SavedLocation.Revision++;
    Check(apply(bad) == R::EvidenceMismatch, "wrong evidence revision");
    bad = valid; bad.Tile.Root++;
    Check(apply(bad) == R::EvidenceMismatch, "wrong evidence tile");
    bad = valid; bad.To.Orientation++;
    Check(apply(bad) == R::EvidenceMismatch, "wrong evidence target");
    bad = valid; bad.From.X++;
    Check(apply(bad) == R::EvidenceMismatch, "wrong evidence start");
    bad = valid; bad.Time++;
    Check(apply(bad) == R::EvidenceMismatch, "wrong observation time");
    bad = valid; bad.MoveIndex++;
    Check(apply(bad) == R::EvidenceMismatch, "wrong observation index");
    bad = valid; bad.ToTerrain.Source.Hole = true;
    Check(apply(bad) == R::EvidenceMismatch, "terrain hole");
    bad = valid; bad.ToTerrain.X++;
    Check(apply(bad) == R::EvidenceMismatch, "wrong terrain coordinate");
    bad = valid; bad.ToTerrain.Native.Height += .5f;
    Check(apply(bad) == R::EvidenceMismatch, "terrain mismatch");
    bad = valid; bad.ToTerrain.Native.Height = std::numeric_limits<float>::quiet_NaN();
    Check(apply(bad) == R::EvidenceMismatch, "nonfinite terrain");
    bad = valid; bad.ToProjection.Distance = 1.0f;
    Check(apply(bad) == R::EvidenceMismatch, "projection distance mismatch");
    bad = valid; bad.FromProjection.Ground = false;
    Check(apply(bad) == R::EvidenceMismatch, "non-ground projection");
    bad = valid; bad.PathLength = 4.0f;
    Check(apply(bad) == R::EvidenceMismatch, "impossible path length");
    bad = valid; bad.PathPoints = 1;
    Check(apply(bad) == R::EvidenceMismatch, "partial straight path");
    bad = valid; bad.CompletePath = false;
    Check(apply(bad) == R::EvidenceUnavailable, "missing completed path");
    bad = valid; bad.Static = StaticRayStatus::Blocked;
    Check(apply(bad) == R::LocalObstruction, "static obstruction");
    bad = valid; bad.Ground = GroundRayStatus::Crossing;
    Check(apply(bad) == R::LocalObstruction, "terrain obstruction");
    bad = valid; bad.Ground = GroundRayStatus::Below;
    Check(apply(bad) == R::EvidenceUnavailable, "below ground unsupported");
    Check(state.LocalPosition(Identity, Location) == Location.Position, "rejections leave candidate unchanged");

    Check(state.Observe(Identity, Location, Movement(2, 2, target)) == O::PositionNeedsEvidence, "new observation");
    Check(apply(valid) == R::EvidenceMismatch, "old evidence expired");
    valid.Time = valid.MoveIndex = 2;
    Check(apply(valid) == R::CandidatePositionAdvanced, "valid candidate advance");
    Check(state.LocalPosition(Identity, Location) == target, "experimental position advanced");
    Check(apply(valid) == R::NoPendingObservation, "evidence cannot replay");
    Check(!state.AssessEntities(Identity, Location, empty), "old entity evidence expired");
    Check(state.Observe(Identity, Location, Movement(3, 3, target)) == O::StationaryObservation, "new local stationary");

    auto distant = target;
    distant.X += 6;
    Check(state.Observe(Identity, Location, Movement(4, 4, distant)) == O::PositionNeedsEvidence, "distant observation");
    Check(apply({}) == R::OutsideBound, "distant movement not eligible");
    auto turn = target;
    turn.Orientation++;
    Check(state.Observe(Identity, Location, Movement(5, 5, turn)) == O::PositionNeedsEvidence, "turn observation");
    Check(apply({}) == R::OutsideBound, "turn not eligible");
    auto falling = Movement(6, 6, Location.Position);
    falling[52] = 0x20;
    falling.resize(63, 0);
    Check(state.Observe(Identity, Location, falling) == O::PositionNeedsEvidence, "fall section observation");
    Check(apply({}) == R::UnsupportedObservation, "fall section not eligible");
    auto unsupported = Movement(7, 7, Location.Position);
    Put(unsupported, 4, 0x80000005);
    Check(state.Observe(Identity, Location, unsupported) == O::PositionNeedsEvidence, "unsupported flags observation");
    Check(apply({}) == R::UnsupportedObservation, "unsupported local flags");
    Check(state.Observe(Identity, Location, Movement(8, 8, Location.Position)) == O::PositionNeedsEvidence, "return observation");
    auto back = WalkEvidence(target, Location.Position, 8, 8);
    Check(state.Observe(Identity, Location, Movement(9, 9, target)) == O::StationaryObservation, "new stationary");
    Check(apply(back) == R::NoPendingObservation, "stationary invalidates pending");
    Check(state.Observe(Identity, Location, Movement(10, 10, Location.Position)) == O::PositionNeedsEvidence, "fresh return");
    back.Time = back.MoveIndex = 10;
    Check(apply(back) == R::CandidatePositionAdvanced, "return advance");
    Check(state.LocalPosition(Identity, Location) == Location.Position, "local return to saved coordinates");
    Check(!state.AssessEntities(Identity, Location, empty), "return cannot revive old entity evidence");
}
void UndergroundMovementEvidenceTests()
{
    using R = LocalMovementAssessment;
    using O = MovementObservation;
    constexpr LocalEntityTile tile{71619, 0, 28, 28, 775971, 777127};
    constexpr ModernCharacterLocation origin{Identity, Guid, 0,
        {1676.7099609375f, 1678.31005859375f, 121.66999816894531f, 0.5f}, 7};
    auto target = origin.Position;
    target.X -= 4;
    target.Y += 3;
    target.Z = 120.719f;
    constexpr WorldEntryWmoSupport start{85944, 712, 1490, 121.67f, 128.306f};
    constexpr WorldEntryWmoSupport end{85944, 712, 1490, 120.719f, 132.039f};
    auto terrain = [&](WorldPosition const& pos)
    {
        return WorldEntryTerrainEvidence{tile.Build, tile.Map, tile.TileX, tile.TileY, tile.Wdt, tile.Root,
            pos.X, pos.Y, {140, 154, false}, {140, 154, false}};
    };
    auto entry = WorldEntryLocalGeometry{origin, terrain(origin.Position), true, true, start, start,
        WorldEntryGroundProjection{origin.Position.X, origin.Position.Y, start.Floor, 0, true}};
    LocalMovementEvidence good{origin, tile, origin.Position, target, 1, 1,
        terrain(origin.Position), terrain(target),
        {origin.Position.X, origin.Position.Y, origin.Position.Z, 0, true},
        {target.X, target.Y, target.Z, 0, true}, StaticRayStatus::Clear, GroundRayStatus::Below,
        true, 3, 2, 5.1f, LocalMovementWmoEvidence{start, start, end, end, true, true}};
    ModernWorldCandidateState state(Identity);
    Check(state.Initialize(Request, origin, entry, 17).has_value(), "underground initialize");
    Check(state.SelectMover(Identity, origin, Mover), "underground mover");
    Check(state.Observe(Identity, origin, Movement(1, 1, target)) == O::PositionNeedsEvidence, "underground observation");
    auto apply = [&](LocalMovementEvidence const& e) { return state.ApplyLocalMovement(Identity, origin, e); };
    auto bad = good;
    bad.Wmo.reset();
    Check(apply(bad) == R::EvidenceUnavailable, "underground missing WMO");
    bad = good; bad.Ground = GroundRayStatus::Above;
    Check(apply(bad) == R::EvidenceMismatch, "underground support in above branch");
    bad = good; bad.Ground = GroundRayStatus::Unknown;
    Check(apply(bad) == R::EvidenceUnavailable, "underground unknown terrain ray");
    bad = good; bad.Ground = GroundRayStatus::Crossing;
    Check(apply(bad) == R::LocalObstruction, "underground crossed terrain");
    bad = good; bad.Static = StaticRayStatus::Blocked;
    Check(apply(bad) == R::LocalObstruction, "underground static obstruction");
    bad = good; bad.Wmo->FromNative.Group++;
    Check(apply(bad) == R::EvidenceMismatch, "underground wrong origin group");
    bad = good; bad.Wmo->ToSource.Parent++;
    Check(apply(bad) == R::EvidenceMismatch, "underground wrong target parent");
    bad = good; bad.Wmo->ToNative.Root++;
    Check(apply(bad) == R::EvidenceMismatch, "underground wrong target root");
    bad = good; bad.Wmo->FromSource.Floor += .02f;
    Check(apply(bad) == R::EvidenceMismatch, "underground floor discrepancy");
    bad = good; bad.Wmo->ToNative.Ceiling += .02f;
    Check(apply(bad) == R::EvidenceMismatch, "underground ceiling discrepancy");
    bad = good; bad.Wmo->ToNative.Floor = std::numeric_limits<float>::quiet_NaN();
    Check(apply(bad) == R::EvidenceMismatch, "underground nonfinite floor");
    bad = good; bad.Wmo->ToNative.Floor = bad.Wmo->ToSource.Floor = target.Z - 2;
    Check(apply(bad) == R::EvidenceMismatch, "underground unsupported floor");
    bad = good; bad.Wmo->ToNative.Ceiling = bad.Wmo->ToSource.Ceiling = target.Z + 1;
    Check(apply(bad) == R::EvidenceMismatch, "underground headroom");
    bad = good; bad.Wmo->ToNative.Ceiling = bad.Wmo->ToSource.Ceiling = 141;
    Check(apply(bad) == R::EvidenceMismatch, "underground ceiling above surface");
    bad = good; bad.Wmo->FromVerticalLos = false;
    Check(apply(bad) == R::EvidenceMismatch, "underground origin vertical obstruction");
    bad = good; bad.Wmo->ToVerticalLos = false;
    Check(apply(bad) == R::EvidenceMismatch, "underground target vertical obstruction");
    bad = good; bad.ToProjection.Z += 1.75f; bad.ToProjection.Distance = 1.75f;
    Check(apply(bad) == R::EvidenceMismatch, "underground projection away from support");
    bad = good; bad.ToTerrain.Source.Hole = true;
    Check(apply(bad) == R::EvidenceMismatch, "underground terrain hole");
    auto other = target;
    other.X += 1;
    Check(state.Observe(Identity, origin, Movement(2, 2, other)) == O::PositionNeedsEvidence,
        "underground other target");
    bad = good; bad.Time = bad.MoveIndex = 2; bad.To = other;
    bad.ToTerrain.X = bad.ToProjection.X = other.X;
    Check(apply(bad) == R::EvidenceMismatch, "underground unverified target");
    Check(state.LocalPosition(Identity, origin) == origin.Position, "underground rejections preserve position");
    Check(state.Observe(Identity, origin, Movement(3, 3, target)) == O::PositionNeedsEvidence,
        "underground fresh observation");
    good.Time = good.MoveIndex = 3;
    Check(apply(good) == R::CandidatePositionAdvanced, "underground valid support");
    Check(state.LocalPosition(Identity, origin) == target, "underground candidate advanced");
    Check(apply(good) == R::NoPendingObservation, "underground replay");
    Check(!state.AssessEntities(Identity, origin, {origin, tile, {}}), "underground old entities expired");
    Check(state.Observe(Identity, origin, Movement(4, 4, origin.Position)) == O::PositionNeedsEvidence,
        "underground return observation");
    bad = good; bad.From = target; bad.To = origin.Position; bad.Time = bad.MoveIndex = 4;
    Check(apply(bad) == R::EvidenceMismatch, "underground return not verified");
    Check(state.LocalPosition(Identity, origin) == target, "underground saved scope preserved");
}

std::string ReadLine(std::istream& input)
{
    std::array<char, 512> buffer{};
    if (!input.getline(buffer.data(), buffer.size()) || input.eof())
        throw std::runtime_error("missing or oversized entity line");

    return std::string(buffer.data(), static_cast<std::size_t>(input.gcount() - 1));
}

char const* EntityName(LocalEntityAssessment result)
{
    switch (result)
    {
        case LocalEntityAssessment::EvidenceUnavailable: return "unavailable";
        case LocalEntityAssessment::LocalObstruction: return "obstructed";
        case LocalEntityAssessment::BelowTerrainNeedsSupport: return "below";
        case LocalEntityAssessment::DisplayUnresolved: return "display_unresolved";
        case LocalEntityAssessment::CandidateLocalEvidenceMatch: return "candidate_match";
    }
    throw std::runtime_error("unknown entity result");
}

void MoveFixture(int argc, char** argv, std::istream& input, bool underground)
{
    using R = LocalMovementAssessment;
    Check(argc == (underground ? 34 : 24), "wrong movement fixture origin fields");
    auto origin = Test::ParseLocation(argv, Identity, Guid);
    auto geometry = Test::ParseLocal(argc, argv, origin);
    auto const& t = geometry.Terrain;
    LocalEntityTile tile{t.Build, t.Map, t.TileX, t.TileY, t.Wdt, t.Root};
    std::istringstream row(ReadLine(input));
    std::array<std::string, 32> fields;
    for (auto& field : fields)
        Check(bool(row >> field), "truncated movement fixture");

    std::string extra;
    Check(!(row >> extra), "unexpected movement fixture fields");
    auto real = [&](std::size_t i) { return Test::Parse<float>(fields.at(i)); };
    auto integer = [&](std::size_t i) { return Test::Parse<std::uint32_t>(fields.at(i)); };
    auto flag = [&](std::size_t i) { return Test::Hole(fields.at(i)); };
    WorldPosition target{real(0), real(1), real(2), real(3)};
    auto terrain = [&](std::size_t i, WorldPosition const& p)
    {
        return WorldEntryTerrainEvidence{tile.Build, tile.Map, tile.TileX, tile.TileY, tile.Wdt, tile.Root,
            p.X, p.Y, {real(i), integer(i+1), flag(i+2)}, {real(i+3), integer(i+4), flag(i+5)}};
    };
    auto projection = [&](std::size_t i)
    {
        return WorldEntryGroundProjection{real(i), real(i+1), real(i+2), real(i+3), flag(i+4)};
    };
    auto stat = integer(26), ground = integer(27), polys = integer(29), points = integer(30);
    Check(stat <= 2 && ground <= 3 && polys <= 256 && points <= 256, "movement fixture enum/count out of range");
    LocalMovementEvidence evidence{origin, tile, origin.Position, target, 1, 1,
        terrain(4, origin.Position), terrain(10, target), projection(16), projection(21),
        static_cast<StaticRayStatus>(stat), static_cast<GroundRayStatus>(ground), flag(28),
        static_cast<std::uint16_t>(polys), static_cast<std::uint16_t>(points), real(31)};
    if (underground)
    {
        std::istringstream supportRow(ReadLine(input));
        std::array<std::string, 22> support;
        for (auto& field : support)
            Check(bool(supportRow >> field), "truncated underground WMO fixture");

        Check(!(supportRow >> extra), "unexpected underground WMO fields");
        auto wmo = [&](std::size_t i)
        {
            return WorldEntryWmoSupport{Test::Parse<std::uint32_t>(support[i]),
                Test::Parse<std::uint32_t>(support[i+1]), Test::Parse<std::uint32_t>(support[i+2]),
                Test::Parse<float>(support[i+3]), Test::Parse<float>(support[i+4])};
        };
        evidence.Wmo = LocalMovementWmoEvidence{wmo(0), wmo(5), wmo(10), wmo(15),
            Test::Hole(support[20]), Test::Hole(support[21])};
    }

    Check(input.peek() == std::char_traits<char>::eof(), "unexpected movement fixture trailing input");
    ModernWorldCandidateState state(Identity);
    Check(state.Initialize(Request, origin, geometry, 17).has_value(), "invalid movement fixture origin");
    Check(state.SelectMover(Identity, origin, Mover), "invalid movement fixture mover");
    Check(state.LocalPosition(Identity, origin) == origin.Position, "movement fixture initial position differs");
    LocalEntityBatch empty{origin, tile, {}};
    Check(state.AssessEntities(Identity, origin, empty).has_value(), "movement fixture prior entity scope");
    Check(state.Observe(Identity, origin, Movement(1, 1, target)) == MovementObservation::PositionNeedsEvidence,
        "movement fixture pending observation unavailable");
    auto apply = [&](LocalMovementEvidence const& e) { return state.ApplyLocalMovement(Identity, origin, e); };
    auto bad = evidence;
    bad.Time++;
    Check(apply(bad) == R::EvidenceMismatch, "movement fixture stale time accepted");
    bad = evidence;
    bad.To.X += .01f;
    Check(apply(bad) == R::EvidenceMismatch, "movement fixture wrong target accepted");
    bad = evidence;
    bad.PathLength = 0;
    Check(apply(bad) == R::EvidenceMismatch, "movement fixture invalid path accepted");
    unsigned rejections = 3;
    if (underground)
    {
        bad = evidence;
        bad.Wmo.reset();
        Check(apply(bad) == R::EvidenceUnavailable, "movement fixture missing underground support accepted");
        bad = evidence;
        bad.Wmo->ToNative.Group++;
        Check(apply(bad) == R::EvidenceMismatch, "movement fixture wrong underground group accepted");
        bad = evidence;
        bad.Wmo->FromSource.Floor += .05f;
        Check(apply(bad) == R::EvidenceMismatch, "movement fixture wrong underground floor accepted");
        rejections += 3;
    }

    Check(state.LocalPosition(Identity, origin) == origin.Position, "movement fixture rejection mutated position");

    Check(apply(evidence) == R::CandidatePositionAdvanced, "movement fixture genuine geometry rejected");
    Check(state.LocalPosition(Identity, origin) == target, "movement fixture position did not advance");
    Check(!state.AssessEntities(Identity, origin, empty), "movement fixture stale entity scope accepted");
    auto stale = origin;
    stale.Revision++;
    Check(!state.LocalPosition(Identity, stale), "movement fixture stale saved scope accepted");
    Check(apply(evidence) == R::NoPendingObservation, "movement fixture replay accepted");
    Check(state.Observe(Identity, origin, Movement(2, 2, target)) == MovementObservation::StationaryObservation,
        "movement fixture new position not stationary");
    std::cout << "move_fixture=true advanced=1 rejections=" << rejections << " replay_rejected=1 "
        "saved_scope_unchanged=1 old_entities_invalidated=1 stationary=1\n";
}
void EntityFixture(int argc, char** argv, std::istream& input)
{
    Check(argc == 24 || argc == 34, "wrong entity fixture origin fields");
    auto origin = Test::ParseLocation(argv, Identity, Guid);
    auto geometry = Test::ParseLocal(argc, argv, origin);
    ModernWorldCandidateState state(Identity);
    Check(state.Initialize(Request, origin, geometry, 17).has_value(), "invalid fixture origin");
    Check(state.SelectMover(Identity, origin, Mover), "invalid fixture mover");
    auto const& t = geometry.Terrain;
    LocalEntityTile tile{t.Build, t.Map, t.TileX, t.TileY, t.Wdt, t.Root};
    auto count = Test::Parse<std::uint32_t>(ReadLine(input));
    Check(count <= 512, "entity fixture count exceeded");
    std::vector<LocalEntityCandidate> candidates;
    candidates.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        std::istringstream row(ReadLine(input));
        std::array<std::string, 12> fields;
        for (auto& field : fields)
            Check(bool(row >> field), "truncated entity field");

        std::string extra;
        Check(!(row >> extra), "unexpected entity field");
        auto kind = Test::Parse<std::uint32_t>(fields[0]);
        auto stat = Test::Parse<std::uint32_t>(fields[7]);
        auto ground = Test::Parse<std::uint32_t>(fields[8]);
        auto header = Test::Parse<std::uint32_t>(fields[11]);
        Check(kind <= 1 && stat <= 2 && ground <= 3 && header <= 4, "entity fixture enum out of range");
        LocalEntitySnapshot entity{static_cast<LocalEntityKind>(kind), Test::Parse<std::uint32_t>(fields[1]),
            Test::Parse<std::int32_t>(fields[2]), {Test::Parse<float>(fields[3]), Test::Parse<float>(fields[4]),
                Test::Parse<float>(fields[5]), Test::Parse<float>(fields[6])}};
        LocalEntityEvidence evidence{origin, tile, entity, static_cast<StaticRayStatus>(stat),
            static_cast<GroundRayStatus>(ground), Test::Parse<std::uint32_t>(fields[9]),
            Test::Parse<std::uint32_t>(fields[10]), static_cast<DisplayHeaderStatus>(header)};
        candidates.push_back({entity, evidence});
    }

    Check(input.peek() == std::char_traits<char>::eof(), "extra entity fixture input");
    auto results = state.AssessEntities(Identity, origin, {origin, tile, candidates});
    Check(results && results->size() == count, "entity batch rejected");
    std::cout << "entity_assessments=" << count << '\n';
    for (auto result : *results)
        std::cout << EntityName(result) << '\n';
}
void Tests()
{
    using R = MovementObservation;
    ModernWorldCandidateState state(Identity);
    Check(!state.SelectMover(Identity, Location, Mover), "mover before initialization");
    Check(state.Observe(Identity, Location, Movement(1, 1)) == R::NotReady, "early movement");
    Check(!state.Initialize(Request, Location, {}, 17), "missing geometry");

    auto wrongOwner = Identity;
    wrongOwner.GameAccount++;
    ModernWorldCandidateState other(wrongOwner);
    Check(!other.Initialize(Request, Location, Evidence, 17), "wrong owner initialization");
    auto req = Request;
    req.Guid[0]++;
    Check(!state.Initialize(req, Location, Evidence, 17), "wrong request GUID");
    auto stale = Location;
    stale.Revision++;
    Check(!state.Initialize(Request, stale, Evidence, 17), "stale evidence");
    auto bad = Evidence;
    bad.VerticalLos = false;
    Check(!state.Initialize(Request, Location, bad, 17), "blocked LOS");
    bad = Evidence;
    bad.Navigation.reset();
    Check(!state.Initialize(Request, Location, bad, 17), "no navigation");
    auto init = state.Initialize(Request, Location, Evidence, 17);
    constexpr std::array<std::uint8_t, 24> Expected{1, 0, 0, 0, 0, 0, 0xA0, 0x3F, 0, 0, 0x20, 0xC0,
        0, 0, 0x70, 0x40, 0, 0, 0, 0x3F, 17, 0, 0, 0};
    Check(init && *init == Expected, "initialization bytes");
    Check(!state.Initialize(Request, Location, Evidence, 17), "duplicate initialization");
    Check(state.Observe(Identity, Location, Movement(1, 1)) == R::NotReady, "movement before mover");
    Check(!state.SelectMover(wrongOwner, Location, Mover), "wrong mover scope");
    Check(!state.SelectMover(Identity, stale, Mover), "stale mover");
    auto wrongMover = Mover;
    wrongMover[2]++;
    Check(!state.SelectMover(Identity, Location, wrongMover), "wrong mover GUID");
    Check(!state.SelectMover(Identity, Location, std::span(Mover).first(3)), "truncated mover");
    Check(state.SelectMover(Identity, Location, Mover), "valid mover");
    Check(!state.SelectMover(Identity, Location, Mover), "duplicate mover");

    auto first = Movement(0, 0);
    Check(state.Observe(wrongOwner, Location, first) == R::InvalidScope, "foreign movement");
    Check(state.Observe(Identity, stale, first) == R::InvalidScope, "stale movement");
    auto wrongLocation = Location;
    wrongLocation.Position.X++;
    Check(state.Observe(Identity, wrongLocation, first) == R::InvalidScope, "replaced position");
    wrongLocation = Location;
    wrongLocation.Guid[0]++;
    Check(state.Observe(Identity, wrongLocation, first) == R::InvalidScope, "replaced GUID");
    wrongLocation = Location;
    wrongLocation.Map++;
    Check(state.Observe(Identity, wrongLocation, first) == R::InvalidScope, "replaced map");
    wrongLocation = Location;
    wrongLocation.Identity.RealmAddress++;
    Check(state.Observe(Identity, wrongLocation, first) == R::InvalidScope, "replaced identity");
    auto wrong = first;
    wrong[2]++;
    Check(state.Observe(Identity, Location, wrong) == R::InvalidScope, "foreign packet GUID");
    wrong = first;
    wrong[8] = 1;
    Check(state.Observe(Identity, Location, wrong) == R::InvalidPayload, "unknown flags");
    wrong = first;
    wrong.push_back(0);
    Check(state.Observe(Identity, Location, wrong) == R::InvalidPayload, "trailing bytes");
    wrong.pop_back();
    wrong.pop_back();
    Check(state.Observe(Identity, Location, wrong) == R::InvalidPayload, "truncated payload");
    auto p = Location.Position;
    p.Z = std::numeric_limits<float>::quiet_NaN();
    Check(state.Observe(Identity, Location, Movement(0, 0, p)) == R::InvalidPayload, "NaN accepted");
    p = Location.Position;
    p.X = 999999;
    Check(state.Observe(Identity, Location, Movement(0, 0, p)) == R::InvalidPosition, "out of grid");
    Check(state.Observe(Identity, Location, first) == R::StationaryObservation, "valid first observation");
    Check(state.Observe(Identity, Location, first) == R::NonIncreasingSequence, "replay");
    Check(state.Observe(Identity, Location, Movement(1, 0)) == R::NonIncreasingSequence, "duplicate index");
    Check(state.Observe(Identity, Location, Movement(0, 1)) == R::NonIncreasingSequence, "duplicate time");
    p = Location.Position;
    p.X += 4;
    Check(state.Observe(Identity, Location, Movement(1, 1, p)) == R::PositionNeedsEvidence, "unverified position");
    Check(state.Observe(Identity, Location, Movement(1, 1, p)) == R::NonIncreasingSequence, "pending replay");
    p = Location.Position;
    p.Orientation++;
    Check(state.Observe(Identity, Location, Movement(2, 2, p)) == R::PositionNeedsEvidence, "unverified turn");
    Check(state.Observe(Identity, Location, Movement(1, 3)) == R::NonIncreasingSequence, "reverse time");
    Check(state.Observe(Identity, Location, Movement(3, 1)) == R::NonIncreasingSequence, "reverse index");
    Check(state.Observe(Identity, Location, Movement(3, 3)) == R::StationaryObservation, "no location mutation");
    constexpr auto Max = std::numeric_limits<std::uint32_t>::max();
    Check(state.Observe(Identity, Location, Movement(Max, Max)) == R::StationaryObservation, "max observation");
    Check(state.Observe(Identity, Location, Movement(0, 0)) == R::NonIncreasingSequence, "rollover");
    Check(!state.Initialize(Request, Location, Evidence, 17), "cannot reset sequence");
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc == 1)
        {
            Tests();
            EntityTests();
            MovementEvidenceTests();
            UndergroundMovementEvidenceTests();
        }
        else
        {
            std::string_view mode(argv[1]);
            if (mode == "--move-fixture" || mode == "--underground-move-fixture")
                MoveFixture(argc, argv, std::cin, mode == "--underground-move-fixture");
            else
            {
                Check(mode == "--entities", "unexpected argument");
                EntityFixture(argc, argv, std::cin);
            }
        }
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
