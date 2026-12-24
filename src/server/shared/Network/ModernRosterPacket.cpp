/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Candidate field layout: TrinityCore / Karrz1/ForeverCore@719197e CharacterPackets.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernRosterPacket.h"
#include "ModernCharacterText.h"
#include "ModernWorldFrame.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <set>
#include <type_traits>
#include <utility>

namespace Forever::World
{
namespace
{
constexpr std::size_t MaxRosterPayload = NormalPayloadLimit - OpcodeBytes - 1;

class Writer
{
public:
    template<class T>
    void Number(T value)
    {
        static_assert(std::is_integral_v<T>);
        if (_bit || !Room(sizeof(T)))
            return Fail();

        auto data = static_cast<std::make_unsigned_t<T>>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i)
            _bytes.push_back(static_cast<std::uint8_t>(data >> (8 * i)));
    }

    void Float(float value) { Number(std::bit_cast<std::uint32_t>(value)); }

    void Bits(std::uint32_t value, unsigned count)
    {
        if (!_valid || count > 32 || (count < 32 && value >= (std::uint32_t(1) << count)))
            return Fail();

        for (unsigned i = 0; i < count; ++i)
        {
            if (!_bit)
            {
                if (!Room(1))
                    return Fail();

                _bytes.push_back(0);
            }
            _bytes.back() |= static_cast<std::uint8_t>(((value >> (count - i - 1)) & 1) << (7 - _bit));
            _bit = (_bit + 1) % 8;
        }
    }

    void Flag(bool value) { Bits(value ? 1u : 0u, 1); }

    void Flags(std::uint8_t value, unsigned count)
    {
        for (unsigned i = 0; i < count; ++i)
            Flag((value >> i) & 1);
    }

    void Align() { _bit = 0; }

    void Bytes(std::span<std::uint8_t const> data)
    {
        if (_bit || !Room(data.size()))
            return Fail();

        _bytes.insert(_bytes.end(), data.begin(), data.end());
    }

    void Guid(ModernGuid const& value)
    {
        auto packed = EncodePackedGuid(value);
        if (!packed)
            return Fail();

        Bytes(*packed);
    }

    void Text(std::string_view text)
    {
        if (!text.empty())
            Bytes({reinterpret_cast<std::uint8_t const*>(text.data()), text.size()});
    }

    bool Valid() const { return _valid; }

    std::optional<std::vector<std::uint8_t>> Finish()
    {
        if (!_valid || _bit)
            return {};

        return std::move(_bytes);
    }

private:
    void Fail() { _valid = false; }
    bool Room(std::size_t size) const { return _valid && size <= MaxRosterPayload - _bytes.size(); }

    std::vector<std::uint8_t> _bytes;
    unsigned _bit = 0;
    bool _valid = true;
};

template<class Collection>
void Count(Writer& out, Collection const& values)
{
    out.Number(static_cast<std::uint32_t>(values.size()));
}

bool ValidEntry(WorldIdentity const& identity, ReferenceRosterSnapshot const& snapshot,
    ReferenceRosterCharacter const& row)
{
    if (!row.Complete || !row.Guid.back() || row.RealmAddress != identity.RealmAddress ||
        row.SuperDistrict != snapshot.SuperDistrict || row.Race == 0 || row.Race > 127 ||
        row.Class == 0 || row.Class > 127 || row.Sex > 1 || row.Level == 0 || row.Level > snapshot.MaxLevel ||
        row.Map < 0 || row.Zone < 0 || row.CreateTime < 0 || row.LastActiveTime < 0 ||
        row.Customizations.size() > MaxCustomizations || row.MailCount || row.MailTypeCount ||
        !ValidCharacterText(row.Name) || !ValidCharacterText(row.Surname, true) ||
        !std::all_of(row.PreloadPosition.begin(), row.PreloadPosition.end(), [](float v) { return std::isfinite(v); }))
        return false;

    std::set<std::uint32_t> options;
    for (auto const& choice : row.Customizations)
        if (!choice.Option || !options.insert(choice.Option).second)
            return false;

    return true;
}

void WriteEntry(Writer& out, ReferenceRosterCharacter const& row)
{
    out.Guid(row.Guid);
    out.Number(row.RealmAddress);
    out.Number(row.Slot);
    out.Number(row.Race);
    out.Number(row.Sex);
    out.Number(row.Class);
    out.Number(row.Spec);
    Count(out, row.Customizations);
    out.Number(row.Level);
    out.Number(row.Map);
    out.Number(row.Zone);
    for (auto position : row.PreloadPosition)
        out.Float(position);
    out.Number(row.GuildClubMemberId);
    out.Guid(row.GuildGuid);
    for (auto flags : row.Flags)
        out.Number(flags);
    out.Number(row.CantLoginReason);
    out.Number(row.PetDisplayId);
    out.Number(row.PetLevel);
    out.Number(row.PetFamilyId);
    for (auto const& item : row.VisualItems)
    {
        out.Number(item.ItemId);
        out.Number(item.TransmogrifiedItemId);
        out.Number(item.Subclass);
        out.Number(item.InventoryType);
        out.Number(item.DisplayId);
        out.Number(item.DisplayEnchantId);
        out.Number(item.SecondaryAppearanceId);
        out.Number(item.SheatheCategory);
    }
    out.Number(row.SaveVersion);
    out.Number(row.CreateTime);
    out.Number(row.LastActiveTime);
    out.Number(row.LastLoginVersion);
    for (auto field : row.Tabard)
        out.Number(field);
    for (auto profession : row.ProfessionIds)
        out.Number(profession);
    out.Number(row.TimerunningSeason);
    out.Number(row.OverrideScreenId);
    out.Number(row.RealmQueue);
    out.Number(row.SuperDistrict);
    for (auto const& choice : row.Customizations)
    {
        out.Number(choice.Option);
        out.Number(choice.Choice);
    }
    out.Bits(static_cast<std::uint32_t>(row.Name.size()), 6);
    out.Bits(static_cast<std::uint32_t>(row.Surname.size()), 6);
    out.Flag(row.FirstLogin);
    out.Flag(row.RealmInfoFound);
    out.Flag(row.RealmOffline);
    out.Align();
    out.Text(row.Name);
    out.Text(row.Surname);
    out.Flag(row.BoostInProgress);
    out.Flag(row.RpeAvailable);
    out.Align();
    out.Number(row.RestrictionFlags);
    out.Number(row.MailCount);
    out.Number(row.MailTypeCount);
    out.Number(row.NoRpeReason);
}
}

std::optional<std::vector<std::uint8_t>> EncodeReferenceRoster(WorldIdentity const& identity,
    ReferenceRosterSnapshot const& snapshot)
{
    if (!ValidWorldIdentity(identity) || !snapshot.Complete || !snapshot.UnsupportedSectionsEmpty ||
        snapshot.MaxLevel < 1 || snapshot.MaxLevel > 255 || snapshot.SuperDistrict <= 0 ||
        snapshot.Characters.size() > MaxLocalRosterRows || snapshot.RaceUnlocks.size() > 127 ||
        snapshot.RaceLimits.size() > 127 || snapshot.ConditionalAppearances.size() > 1024)
        return {};

    Writer out;
    out.Flag(true); // Success, explicitly complete reference snapshot only.
    out.Bits(0, 3); // Local active list, no deleted records or restriction exceptions.
    out.Flag(snapshot.RestrictedNewPlayer);
    out.Flag(snapshot.NewcomerChatCompleted);
    out.Flag(snapshot.RestrictedTrial);
    out.Flag(snapshot.AccountLapsed);
    out.Flag(snapshot.ClassDisableMask.has_value());
    out.Flag(snapshot.ForceSort);
    out.Align();
    Count(out, snapshot.Characters);
    out.Number(std::uint32_t(0)); // Regionwide characters, explicitly absent.
    out.Number(snapshot.MaxLevel);
    Count(out, snapshot.RaceUnlocks);
    Count(out, snapshot.ConditionalAppearances);
    Count(out, snapshot.RaceLimits);
    out.Number(std::uint32_t(0)); // Warband groups, explicitly absent.
    if (snapshot.ClassDisableMask)
        out.Number(*snapshot.ClassDisableMask);

    std::set<ModernGuid> guids;
    std::set<std::uint16_t> slots;
    for (auto const& row : snapshot.Characters)
    {
        if (!ValidEntry(identity, snapshot, row) || !guids.insert(row.Guid).second || !slots.insert(row.Slot).second)
            return {};

        WriteEntry(out, row);
        if (!out.Valid())
            return {};
    }
    std::set<std::uint8_t> races;
    for (auto const& race : snapshot.RaceUnlocks)
    {
        if (!race.Race || race.Race > 127 || !races.insert(race.Race).second ||
            (race.Flags & 0x80) || race.Classes.size() > 127)
            return {};

        out.Number(static_cast<std::int8_t>(race.Race));
        Count(out, race.Classes);
        std::set<std::uint8_t> classes;
        for (auto const& unlock : race.Classes)
        {
            if (!unlock.Class || unlock.Class > 127 || (unlock.Flags & 0xF8) || !classes.insert(unlock.Class).second)
                return {};

            out.Number(static_cast<std::int8_t>(unlock.Class));
            out.Number(unlock.AchievementId);
            out.Flags(unlock.Flags, 3);
            out.Align();
        }
        out.Flags(race.Flags, 7);
        out.Align();
        if (!out.Valid())
            return {};
    }
    std::set<std::pair<std::int32_t, std::int32_t>> conditions;
    for (auto const& condition : snapshot.ConditionalAppearances)
    {
        if (!conditions.emplace(condition.AchievementId, condition.Type).second)
            return {};

        out.Number(condition.AchievementId);
        out.Number(condition.Type);
    }
    races.clear();
    for (auto const& limit : snapshot.RaceLimits)
    {
        if (!limit.Race || limit.Race > 127 || limit.Reason > 1 || !races.insert(limit.Race).second)
            return {};

        out.Number(static_cast<std::int8_t>(limit.Race));
        out.Number(static_cast<std::int8_t>(limit.Reason));
    }
    return out.Finish();
}
}
