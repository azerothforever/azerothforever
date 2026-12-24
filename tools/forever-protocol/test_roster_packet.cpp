/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernRosterPacket.h"
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace Forever::World;

namespace
{
WorldIdentity const Identity{11, 22, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57};

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

ReferenceRosterSnapshot Empty()
{
    ReferenceRosterSnapshot snapshot;
    snapshot.Complete = true;
    snapshot.UnsupportedSectionsEmpty = true;
    snapshot.MaxLevel = 60;
    snapshot.SuperDistrict = 2;
    return snapshot;
}

ReferenceRosterSnapshot Fixture()
{
    auto snapshot = Empty();
    snapshot.RestrictedNewPlayer = true;
    snapshot.RestrictedTrial = true;
    snapshot.ForceSort = true;
    snapshot.ClassDisableMask = 0x10203040;
    ReferenceRosterCharacter row;
    row.Complete = true;
    row.Guid[0] = 0x11;
    row.Guid[7] = 0x22;
    row.Guid[8] = 0x33;
    row.Guid[15] = 0x0C;
    row.RealmAddress = Identity.RealmAddress;
    row.Slot = 3;
    row.Race = 1;
    row.Sex = 1;
    row.Class = 8;
    row.Spec = 0x1234;
    row.Customizations = {{51, 61}, {52, 62}};
    row.Level = 42;
    row.Map = 1;
    row.Zone = 12;
    row.PreloadPosition = {1.25f, -2.5f, 3.75f};
    row.GuildClubMemberId = 0x0102030405060708;
    row.GuildGuid[2] = 0x44;
    row.GuildGuid[15] = 0x20;
    row.Flags = {1, 2, 4, 8};
    row.CantLoginReason = 9;
    row.PetDisplayId = 100;
    row.PetLevel = 10;
    row.PetFamilyId = 7;
    for (std::uint32_t i = 0; i < row.VisualItems.size(); ++i)
        row.VisualItems[i] = {1000 + i, 2000 + i, static_cast<std::uint8_t>(i),
            static_cast<std::uint8_t>(i + 1), 3000 + i, 4000 + i, -5 - static_cast<std::int32_t>(i),
            static_cast<std::uint8_t>(i % 3)};

    row.SaveVersion = 17;
    row.CreateTime = 0x0102030405060708;
    row.LastActiveTime = 0x1112131415161718;
    row.LastLoginVersion = 71619;
    row.Tabard = {-1, 2, 3, 4, 5};
    row.ProfessionIds = {164, 165};
    row.TimerunningSeason = -2;
    row.OverrideScreenId = 321;
    row.RealmQueue = 6;
    row.SuperDistrict = snapshot.SuperDistrict;
    row.Name = "A\xe4\xb8\xad";
    row.Surname = "Xu";
    row.FirstLogin = true;
    row.RealmInfoFound = true;
    row.RpeAvailable = true;
    row.RestrictionFlags = 0x12345678;
    row.NoRpeReason = 4;
    snapshot.Characters = {row};
    snapshot.RaceUnlocks = {{1, {{8, 12345, 5}, {1, 0, 2}}, 0x45}};
    snapshot.ConditionalAppearances = {{10, 2}};
    snapshot.RaceLimits = {{95, 1}};
    return snapshot;
}

void Rejections()
{
    auto snapshot = Fixture();
    auto badIdentity = Identity;
    badIdentity.GameAccount = 0;
    Check(!EncodeReferenceRoster(badIdentity, snapshot), "invalid identity accepted");
    auto reject = [](auto mutate)
    {
        auto bad = Fixture();
        mutate(bad);
        Check(!EncodeReferenceRoster(Identity, bad), "invalid roster snapshot accepted");
    };
    reject([](auto& s) { s.Complete = false; });
    reject([](auto& s) { s.UnsupportedSectionsEmpty = false; });
    reject([](auto& s) { s.Characters.front().Complete = false; });
    reject([](auto& s) { s.Characters.front().RealmAddress++; });
    reject([](auto& s) { s.Characters.front().SuperDistrict++; });
    reject([](auto& s) { s.Characters.front().Guid.back() = 0; });
    reject([](auto& s) { s.Characters.front().GuildGuid.back() = 0; });
    reject([](auto& s) { s.Characters.front().Name = "\xC0\x80"; });
    reject([](auto& s) { s.Characters.front().Surname = "\xED\xA0\x80"; });
    reject([](auto& s) { s.Characters.front().Name = {}; });
    reject([](auto& s) { s.Characters.front().Map = -1; });
    reject([](auto& s) { s.Characters.front().Zone = -1; });
    reject([](auto& s) { s.Characters.front().PreloadPosition[1] = std::numeric_limits<float>::infinity(); });
    reject([](auto& s) { s.Characters.front().Level = 61; });
    reject([](auto& s) { s.Characters.front().MailCount = 1; });
    reject([](auto& s) { s.Characters.front().MailTypeCount = 1; });
    reject([](auto& s) { s.Characters.front().Customizations.push_back({51, 0}); });
    reject([](auto& s) { s.Characters.front().Customizations.resize(251); });
    reject([](auto& s) { s.Characters.push_back(s.Characters.front()); });
    reject([](auto& s) { auto row = s.Characters.front(); ++row.Guid[0]; s.Characters.push_back(row); });
    reject([](auto& s) { s.Characters.resize(65); });
    reject([](auto& s) { s.RaceUnlocks.front().Flags = 128; });
    reject([](auto& s) { s.RaceUnlocks.front().Classes.push_back({8, 0, 0}); });
    reject([](auto& s) { s.RaceLimits.front().Reason = 2; });
    reject([](auto& s) { s.ConditionalAppearances.push_back(s.ConditionalAppearances.front()); });

    auto large = Fixture();
    auto row = large.Characters.front();
    row.Customizations.clear();
    for (std::uint32_t i = 1; i <= MaxCustomizations; ++i)
        row.Customizations.push_back({i, i});
    large.Characters.clear();
    for (std::size_t i = 0; i < MaxLocalRosterRows; ++i)
    {
        row.Slot = static_cast<std::uint16_t>(i);
        row.Guid[0] = static_cast<std::uint8_t>(i + 1);
        large.Characters.push_back(row);
    }
    Check(!EncodeReferenceRoster(Identity, large), "oversize roster payload emitted");
}

void Print(std::vector<std::uint8_t> const& bytes)
{
    for (auto byte : bytes)
        std::cout << std::hex << std::setw(2) << std::setfill('0') << unsigned(byte);
    std::cout << '\n';
}
}

int main(int argc, char** argv)
{
    try
    {
        auto empty = EncodeReferenceRoster(Identity, Empty());
        auto real = EncodeReferenceRoster(Identity, Fixture());
        Check(empty && empty->size() == 30 && (*empty)[0] == 0x80 && (*empty)[1] == 0,
            "empty reference success header");
        Check(real && real->size() > 600 && (*real)[0] == 0x8A && (*real)[1] == 0xC0, "fixture reference header");
        if (argc == 2 && std::string_view(argv[1]) == "--vectors")
        {
            Print(*empty);
            Print(*real);
            return 0;
        }
        Check(argc == 1, "unexpected fixture argument");
        Rejections();
        std::cout << "Bounded reference roster: explicit snapshot, realm, UTF8, GUID, unique slots and options, "
            "unsupported sections and frame limits passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
