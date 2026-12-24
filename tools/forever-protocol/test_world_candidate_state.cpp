/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldCandidateState.h"
#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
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

int main()
{
    try
    {
        Tests();
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
