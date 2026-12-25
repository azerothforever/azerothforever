/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Wdc5.h"
#include <cstdint>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using Bytes = std::vector<std::uint8_t>;

void Put(Bytes& bytes, std::size_t offset, std::uint32_t number)
{
    for (std::size_t i = 0; i < 4; ++i)
        bytes.at(offset + i) = static_cast<std::uint8_t>(number >> (8 * i));
}

Bytes Fixture()
{
    Bytes data(280, 0);
    Put(data, 0, 0x35434457);
    Put(data, 4, 5);
    Put(data, 136, 1);
    Put(data, 140, 1);
    Put(data, 144, 4);
    Put(data, 152, 12);
    Put(data, 156, 42);
    Put(data, 160, 7);
    Put(data, 164, 7);
    Put(data, 172, 0xFFFF0000);
    Put(data, 176, 1);
    Put(data, 188, 24);
    Put(data, 200, 1);
    Put(data, 212, 272);
    Put(data, 216, 1);
    Put(data, 228, 4);
    Put(data, 248, 32U << 16);
    Put(data, 272, 123);
    Put(data, 276, 7);
    return data;
}

void ExpectRejected(std::function<void(Bytes&)> const& mutate)
{
    Bytes data = Fixture();
    mutate(data);
    try
    {
        ReadWdc5(data);
    }
    catch (std::runtime_error const&)
    {
        return;
    }

    throw std::runtime_error("malformed fixture was not rejected");
}
}

int main()
{
    try
    {
        Bytes data = Fixture();
        Wdc5Table table = ReadWdc5(data);
        if (table.RecordCount != 1 || table.RecordSize != 4 || table.LayoutHash != 42 ||
            table.RecordIds != std::vector<std::uint32_t>{7} || table.MinId != 7 || table.MaxId != 7 ||
            table.Columns.size() != 1 || table.Sections.size() != 1)
            throw std::runtime_error("valid fixture produced incorrect metadata");

        // Independent external-ID Cfg_SuperDistrict fixture with two signed fields.
        constexpr std::uint32_t districtOffset = 204 + 40 + 2 * 4 + 2 * 24;
        Bytes district(districtOffset + 12, 0);
        Put(district, 0, 0x35434457);
        Put(district, 4, 5);
        Put(district, 136, 1);
        Put(district, 140, 2);
        Put(district, 144, 8);
        Put(district, 152, 0xFFD9D676);
        Put(district, 156, 0x71CA0374);
        Put(district, 160, 7);
        Put(district, 164, 7);
        Put(district, 172, 0xFFFF0000);
        Put(district, 176, 2);
        Put(district, 188, 48);
        Put(district, 200, 1);
        Put(district, 212, districtOffset);
        Put(district, 216, 1);
        Put(district, 228, 4);
        Put(district, 252, 32U << 16);
        Put(district, 276, (32U << 16) | 32U);
        Put(district, districtOffset, 137);
        Put(district, districtOffset + 4, 0xFFFFFFFF);
        Put(district, districtOffset + 8, 7);
        auto districtTable = ReadWdc5(district);
        auto districts = ReadSuperDistricts(district, districtTable);
        if (districts.size() != 1 || districts[0].Id != 7 || districts[0].ContentSetId != 137 ||
            districts[0].Unknown != -1)
            throw std::runtime_error("Cfg_SuperDistrict external ID/signed values differ");
        districtTable.LayoutHash ^= 1;
        bool wrongDistrictLayout = false;
        try { (void)ReadSuperDistricts(district, districtTable); }
        catch (std::runtime_error const&) { wrongDistrictLayout = true; }
        if (!wrongDistrictLayout)
            throw std::runtime_error("unverified Cfg_SuperDistrict layout accepted");

        ExpectRejected([](Bytes& bytes) { Put(bytes, 0, 0); });
        ExpectRejected([](Bytes& bytes) { bytes.resize(203); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 212, 1000); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 228, 8); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 256, 6); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 136, 2); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 276, 8); });
        ExpectRejected([](Bytes& bytes) { bytes.pop_back(); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 172, 0xFFFF0001); });

        // One readable and one encrypted trailing section.
        // Unavailable records must never be zero-filled.
        Bytes partial = Fixture();
        partial.insert(partial.begin() + 244, 40, 0);
        Put(partial, 136, 2);
        Put(partial, 164, 8);
        Put(partial, 200, 2);
        Put(partial, 212, 312);
        Put(partial, 244, 1);
        Put(partial, 252, 320);
        Put(partial, 256, 1);
        Put(partial, 268, 4);
        Wdc5Table prefix = ReadWdc5Prefix(partial, 328);
        if (prefix.RecordCount != 2 || prefix.RecordIds.size() != 1 || prefix.UnavailableRecords != 1 ||
            prefix.EncryptedSections != 1)
            throw std::runtime_error("partial WDC5 record accounting failed");

        constexpr std::uint32_t inlineOffset = 204 + 40 + 43 * 4 + 43 * 24;
        Bytes inlineData(inlineOffset + 1, 0);
        Put(inlineData, 0, 0x35434457);
        Put(inlineData, 4, 5);
        Put(inlineData, 136, 1);
        Put(inlineData, 140, 43);
        Put(inlineData, 144, 1);
        Put(inlineData, 156, 0xAFC9B0C2);
        Put(inlineData, 160, 7);
        Put(inlineData, 164, 7);
        Put(inlineData, 172, 29U << 16);
        Put(inlineData, 176, 43);
        Put(inlineData, 188, 43 * 24);
        Put(inlineData, 200, 1);
        Put(inlineData, 212, inlineOffset);
        Put(inlineData, 216, 1);
        Put(inlineData, 204 + 40 + 43 * 4 + 29 * 24, 8U << 16);
        inlineData.back() = 7;
        Wdc5Table inlineTable = ReadWdc5(inlineData);
        if (inlineTable.RecordIds != std::vector<std::uint32_t>{7})
            throw std::runtime_error("inline ID fixture did not decode");

        Wdc5Table mapTable{};
        mapTable.TableHash = 0xBD84CD62;
        mapTable.LayoutHash = 0xD43AFAC3;
        mapTable.FieldCount = 26;
        mapTable.Columns.resize(26);
        mapTable.RecordIds = {17, 3};
        mapTable.RecordCopies = {{9, 3}};
        mapTable.UnavailableRecords = 6;
        auto mapRows = ReadMapInventory({}, mapTable);
        if (mapRows.size() != 3 || mapRows[0].MapId != 3 || mapRows[1].MapId != 9 ||
            mapRows[2].MapId != 17 || mapRows[0].Reference || mapRows[1].Reference || mapRows[2].Reference)
            throw std::runtime_error("Map inventory fabricated invalid or unavailable rows");
        mapTable.LayoutHash ^= 1;
        bool wrongMapLayout = false;
        try { (void)ReadMapInventory({}, mapTable); }
        catch (std::runtime_error const&) { wrongMapLayout = true; }
        if (!wrongMapLayout)
            throw std::runtime_error("unverified map inventory accepted");

        Wdc5Table categoryTable{};
        categoryTable.TableHash = 0xC7ED797D;
        categoryTable.LayoutHash = 0x8710BE94;
        categoryTable.FieldCount = 6;
        categoryTable.RecordCount = 2;
        categoryTable.CopyCount = 1;
        categoryTable.Columns.resize(6);
        categoryTable.RecordIds = {9, 1};
        categoryTable.RecordCopies = {{5, 1}};
        if (DescribeCatalog({}, categoryTable, 1068162) != "categoryIDs=1 5 9 ")
            throw std::runtime_error("Cfg_Categories copy IDs differ");
        categoryTable.EncryptedSections = 1;
        bool incompleteCategory = false;
        try { (void)DescribeCatalog({}, categoryTable, 1068162); }
        catch (std::runtime_error const&) { incompleteCategory = true; }
        if (!incompleteCategory)
            throw std::runtime_error("incomplete category table accepted");

        Wdc5Table character{};
        character.TableHash = 0x3067A8F8;
        character.LayoutHash = 0xFEC46FB7;
        character.RecordCount = 2;
        character.RecordSize = 2;
        character.FieldCount = 3;
        character.RecordIds = {10, 11};
        character.Sections = {{0, 2, 0, 0, 0, 0, false}};
        character.Columns = {{0, 8, 0, 0, {}}, {8, 8, 0, 0, {}}, {0, 0, 0, 2, {0xFFFFFFFF, 0, 0}}};
        Bytes baseInfo{1, 2, 3, 4};
        auto combinations = ReadCharBaseInfo(baseInfo, character);
        if (combinations.size() != 2 || combinations[0].Race != 1 || combinations[0].Class != 2 ||
            combinations[1].Race != 3 || combinations[1].OtherFactionRace != -1)
            throw std::runtime_error("CharBaseInfo signed common field decoding failed");
        auto rejectCharacter = [](Bytes const& bytes, Wdc5Table const& table)
        {
            try { ReadCharBaseInfo(bytes, table); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid CharBaseInfo accepted");
        };
        rejectCharacter(Bytes{1, 2, 1, 2}, character);
        rejectCharacter(Bytes{1, 2, 128, 4}, character);
        auto invalidCharacter = character;
        invalidCharacter.Columns[2].Parameters[0] = 256;
        rejectCharacter(baseInfo, invalidCharacter);
        invalidCharacter = character;
        invalidCharacter.LayoutHash ^= 1;
        rejectCharacter(baseInfo, invalidCharacter);
        invalidCharacter = character;
        invalidCharacter.EncryptedSections = 1;
        rejectCharacter(baseInfo, invalidCharacter);

        Wdc5Table creation{};
        creation.TableHash = 0x53F1783C;
        creation.LayoutHash = 0x4F44C796;
        creation.RecordCount = 2;
        creation.RecordSize = 4;
        creation.FieldCount = 51;
        creation.RecordIds = {1, 2};
        creation.Sections = {{0, 2, 0, 0, 0, 0, false}};
        creation.Columns.resize(51);
        creation.Columns[15] = {0, 32, 0, 0, {}};
        creation.Columns[16] = {0, 0, 0, 2, {7, 0, 0}};
        creation.Columns[26] = {0, 0, 0, 2, {1, 0, 0}};
        creation.Columns[28] = {0, 0, 0, 2, {0xFFFFFFFF, 0, 0}};
        Bytes flags{0x01, 0, 0, 0, 0x00, 0x02, 0, 0};
        auto raceCreation = ReadRaceCreation(flags, creation);
        if (raceCreation.size() != 2 || raceCreation[0].Flags != 1 || raceCreation[1].Flags != 512 ||
            raceCreation[0].FactionId != 7 || raceCreation[1].StartingLevel != 1 ||
            raceCreation[1].PlayableRaceBit != -1)
            throw std::runtime_error("race creation field decoding failed");
        bool invalidRace = false;
        creation.LayoutHash ^= 1;
        try { ReadRaceCreation(flags, creation); }
        catch (std::runtime_error const&) { invalidRace = true; }
        if (!invalidRace)
            throw std::runtime_error("unverified race creation layout accepted");
        creation.TableHash = 0xF5889D8C;
        creation.LayoutHash = 0xAFC9B0C2;
        creation.FieldCount = 43;
        creation.Columns.resize(43);
        creation.Columns[14] = {0, 32, 0, 0, {}};
        creation.Columns[15] = {0, 0, 0, 2, {7, 0, 0}};
        auto classCreation = ReadClassCreation(flags, creation);
        if (classCreation.size() != 2 || classCreation[0].Flags != 1 || classCreation[1].StartingLevel != 7)
            throw std::runtime_error("class creation field decoding failed");

        auto inlineAppearance = [](std::uint32_t hash, std::uint32_t layout, std::uint32_t fields,
            std::uint32_t index, std::uint32_t bits, std::uint32_t id)
        {
            std::size_t width = (bits + 7) / 8;
            std::uint32_t recordOffset = 204 + 40 + fields * 4 + fields * 24;
            Bytes fixture(recordOffset + width, 0);
            Put(fixture, 0, 0x35434457);
            Put(fixture, 4, 5);
            Put(fixture, 136, 1);
            Put(fixture, 140, fields);
            Put(fixture, 144, static_cast<std::uint32_t>(width));
            Put(fixture, 152, hash);
            Put(fixture, 156, layout);
            Put(fixture, 160, id);
            Put(fixture, 164, id);
            Put(fixture, 172, index << 16);
            Put(fixture, 176, fields);
            Put(fixture, 188, fields * 24);
            Put(fixture, 200, 1);
            Put(fixture, 212, recordOffset);
            Put(fixture, 216, 1);
            auto column = 204 + 40 + fields * 4 + index * 24;
            Put(fixture, column, bits << 16);
            Put(fixture, column + 8, 5);
            Put(fixture, column + 16, bits);
            for (std::size_t i = 0; i < width; ++i)
                fixture[recordOffset + i] = static_cast<std::uint8_t>(id >> (i * 8));
            return fixture;
        };
        auto model = inlineAppearance(0x49349C6E, 0x03FAB755, 17, 2, 10, 300);
        auto option = inlineAppearance(0x2FB7905B, 0xDCC2A86E, 13, 1, 15, 1200);
        auto choice = inlineAppearance(0x681D0F3D, 0x9559C358, 11, 1, 18, 65000);
        if (ReadWdc5(model).RecordIds != std::vector<std::uint32_t>{300} ||
            ReadWdc5(option).RecordIds != std::vector<std::uint32_t>{1200} ||
            ReadWdc5(choice).RecordIds != std::vector<std::uint32_t>{65000})
            throw std::runtime_error("appearance inline IDs failed");
        auto creature = inlineAppearance(0xBFDAF9F1, 0x7275F5F6, 28, 0, 19, 142000);
        if (ReadWdc5(creature).RecordIds != std::vector<std::uint32_t>{142000})
            throw std::runtime_error("creature display inline ID failed");

        auto rejectInline = [](Bytes const& bytes)
        {
            try { ReadWdc5(bytes); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid appearance inline ID accepted");
        };
        rejectInline(inlineAppearance(0x49349C6E, 0x03FAB755, 17, 2, 9, 200));
        rejectInline(inlineAppearance(0x49349C6E, 0x03FAB755, 17, 2, 10, 512));
        rejectInline(inlineAppearance(0x49349C60, 0x03FAB755, 17, 2, 10, 300));
        rejectInline(inlineAppearance(0xBFDAF9F1, 0x7275F5F6, 28, 0, 18, 120000));
        rejectInline(inlineAppearance(0xBFDAF9F1, 0x7275F5F6, 28, 0, 19, 262144));
        rejectInline(inlineAppearance(0xBFDAF9F0, 0x7275F5F6, 28, 0, 19, 142000));

        auto objects = inlineAppearance(0x13C403A5, 0x44BD453C, 14, 3, 21, 706263);
        if (ReadWdc5(objects).RecordIds != std::vector<std::uint32_t>{706263})
            throw std::runtime_error("GameObjects inline ID failed");

        rejectInline(inlineAppearance(0x13C403A5, 0x44BD453C, 14, 3, 20, 100000));
        rejectInline(inlineAppearance(0x13C403A5, 0x44BD453C, 14, 3, 21, 1048576));
        rejectInline(inlineAppearance(0x13C403A4, 0x44BD453C, 14, 3, 21, 706263));

        Wdc5Table display{};
        display.TableHash = 0xBFDAF9F1;
        display.LayoutHash = 0x7275F5F6;
        display.RecordCount = 2;
        display.UnavailableRecords = 1;
        display.EncryptedSections = 1;
        display.RecordSize = 2;
        display.FieldCount = 28;
        display.RecordIds = {1};
        display.Sections = {{0, 1, 0, 0, 0, 0, false}, {2, 1, 0, 0, 0, 0, true}};
        display.Columns.resize(28);
        display.Columns[1] = {0, 16, 0, 0, {}};
        if (DescribeCatalog(Bytes{7, 0}, display, 1108759) != "creatureDisplayID=1 source=1 model=7\n")
            throw std::runtime_error("display partial fixture mismatch");

        Wdc5Table modelData{};
        modelData.TableHash = 0x7F695FA5;
        modelData.LayoutHash = 0x0F5449F8;
        modelData.RecordCount = 1;
        modelData.RecordSize = 4;
        modelData.FieldCount = 34;
        modelData.RecordIds = {7};
        modelData.CopyCount = 1;
        modelData.RecordCopies = {{9, 7}};
        modelData.Sections = {{0, 1, 0, 0, 0, 1, false}};
        modelData.Columns.resize(34);
        modelData.Columns[2] = {0, 32, 0, 0, {}};
        if (DescribeCatalog(Bytes{42, 0, 0, 0}, modelData, 1365368) !=
            "creatureModelID=7 source=7 file=42\ncreatureModelID=9 source=7 file=42\n")
            throw std::runtime_error("model copy fixture mismatch");

        Wdc5Table object{};
        object.TableHash = 0x6D100DCB;
        object.LayoutHash = 0x16D1DD61;
        object.RecordCount = 1;
        object.RecordSize = 4;
        object.FieldCount = 9;
        object.RecordIds = {3};
        object.CopyCount = 1;
        object.RecordCopies = {{4, 3}};
        object.Sections = {{0, 1, 0, 0, 0, 1, false}};
        object.Columns.resize(9);
        object.Columns[1] = {0, 32, 0, 0, {}};
        object.Columns[5] = {0, 0, 0, 2, {1, 0, 0}};
        object.Columns[6] = {0, 0, 0, 2, {7, 0, 0}};
        object.Columns[7] = {0, 0, 0, 2, {0xFFFFFFFF, 0, 0}};
        if (DescribeCatalog(Bytes{0xFF, 0xFF, 0xFF, 0xFF}, object, 1266277) !=
            "gameObjectDisplayID=3 source=3 file=-1 alternate=1 creature=7 item=-1\n"
            "gameObjectDisplayID=4 source=3 file=-1 alternate=1 creature=7 item=-1\n")
            throw std::runtime_error("object signed/copy fixture mismatch");

        auto rejectDisplay = [](Wdc5Table const& t, std::uint32_t fid)
        {
            try { (void)DescribeCatalog(Bytes{0, 0, 0, 0}, t, fid); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("unverified display catalog accepted");
        };
        auto badDisplay = display;
        badDisplay.Columns[1] = {0, 0, 0, 2, {65536, 0, 0}};
        rejectDisplay(badDisplay, 1108759);
        badDisplay = display;
        badDisplay.LayoutHash ^= 1;
        rejectDisplay(badDisplay, 1108759);
        badDisplay = display;
        badDisplay.UnavailableRecords = 0;
        rejectDisplay(badDisplay, 1108759);

        auto firstIdByte = model[model.size() - 2], secondIdByte = model.back();
        model.push_back(firstIdByte);
        model.push_back(secondIdByte);
        Put(model, 136, 2);
        Put(model, 216, 2);
        rejectInline(model);

        Wdc5Table appearance{};
        appearance.TableHash = 0xA7E150FE;
        appearance.LayoutHash = 0xA203BC29;
        appearance.RecordCount = 1;
        appearance.RecordSize = 4;
        appearance.FieldCount = 4;
        appearance.RecordIds = {1};
        appearance.Sections = {{0, 1, 0, 0, 0, 0, false}};
        appearance.Columns = {{0, 0, 0, 2, {95, 0, 0}}, {0, 32, 0, 0, {}},
            {0, 0, 0, 2, {0xFFFFFFFF, 0, 0}}, {0, 0, 0, 2, {17, 0, 0}}};
        if (DescribeCatalog(Bytes{7, 0, 0, 0}, appearance, 3490304) !=
            "raceModelID=1 race=95 model=7 sex=-1 slots=17\n")
            throw std::runtime_error("race/model relationship fixture mismatch");
        appearance.Columns[0].Parameters[0] = 256;
        bool badAppearance = false;
        try { DescribeCatalog(Bytes{7, 0, 0, 0}, appearance, 3490304); }
        catch (std::runtime_error const&) { badAppearance = true; }
        if (!badAppearance)
            throw std::runtime_error("out-of-range race/model byte accepted");

        Wdc5Table requirement{};
        requirement.TableHash = 0x61431A65;
        requirement.LayoutHash = 0xCA154412;
        requirement.RecordCount = 1;
        requirement.RecordSize = 1;
        requirement.FieldCount = 9;
        requirement.RecordIds = {5};
        requirement.CopyCount = 1;
        requirement.RecordCopies = {{9, 5}};
        requirement.Sections = {{0, 1, 0, 0, 0, 0, false}};
        requirement.Columns.resize(9);
        for (std::size_t i = 1; i < 8; ++i)
            requirement.Columns[i] = {0, 0, 0, 2, {}};
        requirement.Columns[8] = {0, 1, 16, 4, {0, 1, 2}};
        requirement.Columns[8].ExtraOffset = 1;
        Bytes reqData(17, 0);
        reqData.front() = 1;
        Put(reqData, 9, 0x12345678);
        Put(reqData, 13, 0x87654321);
        auto reqOutput = DescribeCatalog(reqData, requirement, 3450453);
        if (reqOutput.find("appearanceReqID=9") == std::string::npos ||
            reqOutput.find("raceMaskLow=305419896 raceMaskHigh=2271560481") == std::string::npos)
            throw std::runtime_error("requirement copy/pallet array decoding failed");
        auto rejectReq = [&](Wdc5Table const& table)
        {
            try { DescribeCatalog(reqData, table, 3450453); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid requirement pallet array accepted");
        };
        auto badReq = requirement;
        badReq.Columns[8].Parameters[2] = 1;
        rejectReq(badReq);
        badReq = requirement;
        badReq.Columns[8].ExtraBytes = 8;
        rejectReq(badReq);

        Wdc5Table creatureCatalog{};
        creatureCatalog.TableHash = 0xC9D6B6B3;
        creatureCatalog.LayoutHash = 0x6E14C900;
        creatureCatalog.RecordCount = 1;
        creatureCatalog.RecordSize = 8;
        creatureCatalog.FieldCount = 11;
        creatureCatalog.RecordIds = {5};
        creatureCatalog.CopyCount = 1;
        creatureCatalog.RecordCopies = {{9, 5}};
        creatureCatalog.StringBytes = 2;
        creatureCatalog.Sections = {{0, 1, 2, 0, 0, 0, false}};
        creatureCatalog.Columns.resize(11);
        creatureCatalog.Columns[0] = {0, 32, 0, 0, {}};
        creatureCatalog.Columns[8] = {32, 1, 32, 4, {32, 1, 4}};
        creatureCatalog.Columns[8].ExtraOffset = 10;
        Bytes creatureData(42, 0);
        Put(creatureData, 0, 8);
        creatureData[4] = 1;
        creatureData[8] = 'A';
        Put(creatureData, 26, 17);
        Put(creatureData, 30, 18);
        Put(creatureData, 34, 0);
        Put(creatureData, 38, 20);
        if (DescribeCatalog(creatureData, creatureCatalog, 841631) !=
            "creatureID=5 source=5 nameHex=41 display0=17 display1=18 display2=0 display3=20\n"
            "creatureID=9 source=5 nameHex=41 display0=17 display1=18 display2=0 display3=20\n")
            throw std::runtime_error("creature name/display fixture mismatch");

        auto rejectCreature = [&](Wdc5Table const& table)
        {
            try { (void)DescribeCatalog(creatureData, table, 841631); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid creature catalog accepted");
        };
        auto badCreature = creatureCatalog;
        badCreature.LayoutHash ^= 1;
        rejectCreature(badCreature);
        badCreature = creatureCatalog;
        badCreature.Columns[8].Parameters[2] = 3;
        rejectCreature(badCreature);
        badCreature = creatureCatalog;
        badCreature.Columns[8].ExtraBytes = 16;
        rejectCreature(badCreature);
        Put(creatureData, 38, 0xFFFFFFFF);
        rejectCreature(creatureCatalog);

        Wdc5Table gameObject{};
        gameObject.TableHash = 0x13C403A5;
        gameObject.LayoutHash = 0x44BD453C;
        gameObject.RecordCount = 1;
        gameObject.RecordSize = 44;
        gameObject.FieldCount = 14;
        gameObject.PackedOffset = 32;
        gameObject.RecordIds = {80};
        gameObject.Sections = {{204, 1, 0, 0, 20, 0, false}};
        gameObject.Columns = {
            {0, 32, 0, 0, {}}, {32, 96, 0, 0, {}}, {128, 128, 0, 0, {}},
            {256, 21, 0, 5, {0, 21, 0}}, {277, 13, 0, 5, {21, 13, 0}},
            {290, 18, 0, 5, {34, 18, 0}}, {308, 2, 4, 3, {52, 2, 0}, 268},
            {310, 6, 4, 3, {54, 6, 0}, 272}, {316, 2, 4, 3, {60, 2, 0}, 276},
            {318, 0, 0, 2, {}}, {318, 0, 0, 2, {}}, {318, 0, 0, 2, {}}, {318, 0, 0, 2, {}},
            {318, 3, 32, 4, {62, 3, 8}, 280}};
        Bytes goData(312, 0);
        Put(goData, 184, 1);
        Put(goData, 208, 0x3F800000);
        Put(goData, 212, 0x40000000);
        Put(goData, 216, 0x40400000);
        Put(goData, 232, 0x3F800000);
        Put(goData, 236, 80);
        Put(goData, 240, 20 << 2);
        Put(goData, 248, 1);
        Put(goData, 272, 0x3F800000);
        Put(goData, 276, 5);
        if (DescribeCatalog(goData, gameObject, 841620) !=
            "gameObjectID=80 owner=0 display=20 nameHex=- posBits=1065353216,1073741824,1077936128 "
            "rotBits=0,0,0,1065353216 flags=0 scaleBits=1065353216 type=5 phaseUse=0 phase=0 phaseGroup=0\n")
            throw std::runtime_error("GameObjects source fixture mismatch");

        auto rejectGameObjects = [&](Wdc5Table const& table)
        {
            try { (void)DescribeCatalog(goData, table, 841620); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid GameObjects source accepted");
        };
        auto badGo = gameObject;
        badGo.Columns[1].BitSize = 64;
        rejectGameObjects(badGo);
        badGo = gameObject;
        badGo.Columns[4].Parameters[1] = 12;
        rejectGameObjects(badGo);
        Put(goData, 264, 1);
        rejectGameObjects(gameObject);
        Put(goData, 264, 0);
        Put(goData, 236, 80 | (1 << 21));
        rejectGameObjects(gameObject);
        Put(goData, 236, 80);
        Put(goData, 208, 0x7FC00000);
        rejectGameObjects(gameObject);
        Wdc5Table names{};
        names.TableHash = 0x46C66698;
        names.LayoutHash = 0x782EE721;
        names.RecordCount = 2;
        names.FieldCount = 1;
        names.RecordSize = names.PackedOffset = 4;
        names.StringBytes = 4;
        names.CopyCount = 1;
        names.RecordIds = {7, 8};
        names.RecordCopies = {{9, 7}};
        names.Columns = {{0, 32, 0, 0, {}}};
        names.Sections = {{204, 2, 4, 8, 0, 1, false}};
        Bytes nameData(240);
        Put(nameData, 204, 9);
        nameData[213] = 'A';
        if (DescribeCatalog(nameData, names, 1990283) !=
            "spellNameID=7 source=7 nameBytes=1\nspellNameID=8 source=8 nameBytes=0\n"
            "spellNameID=9 source=7 nameBytes=1\n")
            throw std::runtime_error("SpellName record and copy fixture mismatch");

        Wdc5Table effects{};
        effects.TableHash = 0xF04238A5;
        effects.LayoutHash = 0x5362E3D4;
        effects.RecordCount = 1;
        effects.FieldCount = 29;
        effects.RecordSize = 26;
        effects.PackedOffset = 2;
        effects.RecordIds = {42};
        effects.Sections = {{204, 1, 0, 4, 20, 0, false}};
        effects.Columns.resize(29);
        effects.Columns[0] = {0, 16, 0, 0, {}};
        effects.Columns[1] = {16, 16, 0, 0, {}};
        effects.Columns[2] = {32, 32, 0, 0, {}};
        effects.Columns[3] = {64, 32, 0, 0, {}};
        effects.Columns[15] = {128, 32, 0, 0, {}};
        Bytes effectData(254);
        Put(effectData, 184, 1);
        Put(effectData, 204, 0x0002FFFF);
        Put(effectData, 208, 1);
        Put(effectData, 212, 3);
        Put(effectData, 220, 9);
        Put(effectData, 234, 1);
        Put(effectData, 238, 7);
        Put(effectData, 242, 7);
        Put(effectData, 246, 7);
        if (DescribeCatalog(effectData, effects, 1140088) !=
            "spellEffectID=42 spell=7 index=1 difficulty=2 effect=3 aura=-1 trigger=9\n")
            throw std::runtime_error("SpellEffect relationship fixture mismatch");

        auto rejectSpell = [](Bytes const& data, Wdc5Table const& table, std::uint32_t file)
        {
            try { (void)DescribeCatalog(data, table, file); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid Spell catalog accepted");
        };
        auto badNames = names;
        badNames.RecordCopies = {{9, 999}};
        rejectSpell(nameData, badNames, 1990283);
        badNames = names;
        badNames.LayoutHash++;
        rejectSpell(nameData, badNames, 1990283);
        Put(nameData, 204, 999);
        rejectSpell(nameData, names, 1990283);
        auto badEffects = effects;
        badEffects.Sections[0].RelationBytes = 19;
        rejectSpell(effectData, badEffects, 1140088);
        Put(effectData, 250, 1);
        rejectSpell(effectData, effects, 1140088);
        Put(effectData, 250, 0);
        Put(effectData, 238, 8);
        rejectSpell(effectData, effects, 1140088);
        Put(effectData, 238, 7);
        Put(effectData, 234, 2);
        rejectSpell(effectData, effects, 1140088);

        auto skillInline = [](std::uint32_t hash, std::uint32_t layout, std::uint32_t fields,
            std::uint32_t index, std::uint32_t bits)
        {
            auto offset = 244 + fields * 28;
            Bytes bytes(offset + 4, 0);
            Put(bytes, 0, 0x35434457);
            Put(bytes, 4, 5);
            Put(bytes, 136, 1);
            Put(bytes, 140, fields);
            Put(bytes, 144, 4);
            Put(bytes, 152, hash);
            Put(bytes, 156, layout);
            Put(bytes, 160, 7);
            Put(bytes, 164, 7);
            Put(bytes, 172, index << 16);
            Put(bytes, 176, fields);
            Put(bytes, 188, fields * 24);
            Put(bytes, 200, 1);
            Put(bytes, 212, offset);
            Put(bytes, 216, 1);
            auto column = 244 + fields * 4 + index * 24;
            Put(bytes, column, bits << 16);
            Put(bytes, column + 8, 5);
            Put(bytes, column + 16, bits);
            Put(bytes, offset, 7);
            return bytes;
        };
        auto skillIndex = skillInline(0xB53DC9D6, 0x6763217C, 15, 5, 13);
        auto abilityIndex = skillInline(0xFF4446F6, 0x224F7EA0, 18, 2, 17);
        if (ReadWdc5(skillIndex).RecordIds != std::vector<std::uint32_t>{7} ||
            ReadWdc5(abilityIndex).RecordIds != std::vector<std::uint32_t>{7})
            throw std::runtime_error("skill inline ID fixture mismatch");

        auto rejectSkillInline = [](Bytes const& bytes)
        {
            try { (void)ReadWdc5(bytes); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("unverified skill inline ID accepted");
        };
        Put(skillIndex, 244 + 15 * 4 + 5 * 24 + 16, 12);
        rejectSkillInline(skillIndex);
        Put(abilityIndex, 156, 0);
        rejectSkillInline(abilityIndex);

        Wdc5Table skill{};
        skill.TableHash = 0xB53DC9D6;
        skill.LayoutHash = 0x6763217C;
        skill.RecordCount = 1;
        skill.FieldCount = 15;
        skill.RecordSize = 28;
        skill.PackedOffset = 20;
        skill.RecordIds = {6};
        skill.Sections = {{204, 1, 0, 0, 0, 0, false}};
        skill.Columns.resize(15);
        skill.Columns[5] = {160, 13, 0, 5, {0, 13, 0}};
        skill.Columns[9] = {0, 0, 0, 2, {3, 0, 0}};
        skill.Columns[12] = {0, 0, 0, 2, {7, 0, 0}};
        Bytes skillData(232);
        Put(skillData, 224, 6);
        if (DescribeCatalog(skillData, skill, 1240935) != "skillLineID=6 parent=3 spellBook=7\n")
            throw std::runtime_error("SkillLine fixture mismatch");

        Wdc5Table ability{};
        ability.TableHash = 0xFF4446F6;
        ability.LayoutHash = 0x224F7EA0;
        ability.RecordCount = 1;
        ability.FieldCount = 18;
        ability.RecordSize = 20;
        ability.PackedOffset = 8;
        ability.RecordIds = {42};
        ability.Sections = {{204, 1, 0, 0, 20, 0, false}};
        ability.Columns.resize(18);
        ability.Columns[2] = {64, 17, 0, 5, {0, 17, 0}};
        ability.Columns[3] = {81, 13, 0, 5, {17, 13, 0}};
        ability.Columns[4] = {0, 0, 0, 2, {7, 0, 0}};
        ability.Columns[5] = {0, 0, 0, 2, {1, 0, 0}};
        ability.Columns[6] = {0, 0, 0, 2, {128, 0, 0}};
        ability.Columns[8] = {0, 0, 0, 2, {2, 0, 0}};
        ability.Columns[17] = {132, 5, 8, 4, {68, 5, 2}, 244};
        Bytes abilityData(252);
        Put(abilityData, 184, 1);
        Put(abilityData, 212, 42 | (6 << 17));
        Put(abilityData, 224, 1);
        Put(abilityData, 228, 6);
        Put(abilityData, 232, 6);
        Put(abilityData, 236, 6);
        Put(abilityData, 244, 0xFFFFFFFF);
        Put(abilityData, 248, 123);
        if (DescribeCatalog(abilityData, ability, 1266278) !=
            "abilityRaceColumn compression=4 offset=132 size=5 packedOffset=68 width=5 array=2\n"
            "skillAbilityID=42 skill=6 spell=7 classMask=128 acquire=2 rank=1 race0=4294967295 race1=123\n")
            throw std::runtime_error("SkillLineAbility relationship and mask fixture mismatch");

        auto badAbility = ability;
        badAbility.Columns[17].Parameters[2] = 3;
        rejectSpell(abilityData, badAbility, 1266278);
        Put(abilityData, 212, 42 | (7 << 17));
        rejectSpell(abilityData, ability, 1266278);
        Put(abilityData, 212, 42 | (6 << 17));
        Put(abilityData, 220, 1 << 4);
        rejectSpell(abilityData, ability, 1266278);

        Wdc5Table item{};
        item.TableHash = 0x50238EC2;
        item.LayoutHash = 0x9A2A4834;
        item.RecordCount = 1;
        item.FieldCount = 16;
        item.RecordSize = 9;
        item.RecordIds = {5};
        item.CopyCount = 1;
        item.RecordCopies = {{6, 5}};
        item.Sections = {{204, 1, 0, 4, 0, 1, false}};
        item.Columns.resize(16);
        item.Columns[0] = {0, 0, 0, 2, {2, 0, 0}};
        item.Columns[1] = {0, 0, 0, 2, {3, 0, 0}};
        item.Columns[3] = {0, 0, 0, 2, {0xFFFFFFFF, 0, 0}};
        item.Columns[7] = {0, 0, 0, 2, {7, 0, 0}};
        Bytes itemData(225);
        if (DescribeCatalog(itemData, item, 841626) !=
            "itemID=5 source=5 class=2 subclass=3 inventory=-1 icon=7\n"
            "itemID=6 source=5 class=2 subclass=3 inventory=-1 icon=7\n")
            throw std::runtime_error("Item copy fixture differs");

        auto badItem = item;
        badItem.RecordCopies = {{6, 7}};
        rejectSpell(itemData, badItem, 841626);
        badItem = item;
        badItem.Columns[1].Parameters[0] = 256;
        rejectSpell(itemData, badItem, 841626);

        Wdc5Table itemClass{};
        itemClass.TableHash = 0xB977271E;
        itemClass.LayoutHash = 0x35680EB8;
        itemClass.RecordCount = 1;
        itemClass.FieldCount = 4;
        itemClass.RecordSize = 8;
        itemClass.RecordIds = {3};
        itemClass.Sections = {{204, 1, 0, 4, 0, 0, false}};
        itemClass.Columns.resize(4);
        itemClass.Columns[1] = {0, 0, 0, 2, {0xFFFFFFFF, 0, 0}};
        Bytes itemClassData(216);
        if (DescribeCatalog(itemClassData, itemClass, 1140189) != "itemClassID=3 class=-1\n")
            throw std::runtime_error("ItemClass ID fixture differs");

        Wdc5Table itemEffect{};
        itemEffect.TableHash = 0x4002A5B1;
        itemEffect.LayoutHash = 0x4CA77678;
        itemEffect.RecordCount = 1;
        itemEffect.FieldCount = 9;
        itemEffect.RecordSize = 7;
        itemEffect.RecordIds = {8};
        itemEffect.CopyCount = 1;
        itemEffect.RecordCopies = {{9, 8}};
        itemEffect.Sections = {{204, 1, 0, 4, 0, 1, false}};
        itemEffect.Columns.resize(9, {0, 0, 0, 2, {}});
        itemEffect.Columns[1].Parameters[0] = 2;
        itemEffect.Columns[2].Parameters[0] = 0xFFFFFFFF;
        itemEffect.Columns[3].Parameters[0] = 0xFFFFFFFF;
        itemEffect.Columns[6].Parameters[0] = 7;
        Bytes itemEffectData(223);
        if (DescribeCatalog(itemEffectData, itemEffect, 969941) !=
            "itemEffectID=8 source=8 slotRaw=0 triggerRaw=2 chargesRaw=4294967295 cooldown=-1 categoryCooldown=0 "
            "categoryRaw=0 spell=7 specRaw=0 condition=0\n"
            "itemEffectID=9 source=8 slotRaw=0 triggerRaw=2 chargesRaw=4294967295 cooldown=-1 categoryCooldown=0 "
            "categoryRaw=0 spell=7 specRaw=0 condition=0\n")
            throw std::runtime_error("ItemEffect copy fixture differs");

        auto rawItemEffect = itemEffect;
        rawItemEffect.Columns[5].Parameters[0] = 65536;
        if (DescribeCatalog(itemEffectData, rawItemEffect, 969941).find("categoryRaw=65536") == std::string::npos)
            throw std::runtime_error("ItemEffect out-of-width raw value truncated");

        auto badItemEffect = itemEffect;
        badItemEffect.LayoutHash++;
        rejectSpell(itemEffectData, badItemEffect, 969941);

        Wdc5Table itemLink{};
        itemLink.TableHash = 0x00CB674F;
        itemLink.LayoutHash = 0x96F083AD;
        itemLink.RecordCount = 1;
        itemLink.FieldCount = 1;
        itemLink.RecordSize = 3;
        itemLink.RecordIds = {7};
        itemLink.Sections = {{204, 1, 0, 4, 20, 0, false}};
        itemLink.Columns = {{0, 0, 0, 2, {8, 0, 0}}};
        Bytes itemLinkData(231);
        Put(itemLinkData, 184, 1);
        Put(itemLinkData, 211, 1);
        Put(itemLinkData, 215, 5);
        Put(itemLinkData, 219, 5);
        Put(itemLinkData, 223, 5);
        if (DescribeCatalog(itemLinkData, itemLink, 3177687) != "itemEffectLinkID=7 item=5 effect=8\n")
            throw std::runtime_error("ItemXItemEffect parent relationship fixture differs");

        Put(itemLinkData, 227, 1);
        rejectSpell(itemLinkData, itemLink, 3177687);
        Put(itemLinkData, 227, 0);
        Put(itemLinkData, 219, 6);
        rejectSpell(itemLinkData, itemLink, 3177687);
        auto badLink = itemLink;
        badLink.Sections[0].RelationBytes = 19;
        rejectSpell(itemLinkData, badLink, 3177687);

        // Two variable rows, one copy and an explicitly unavailable encrypted tail.
        Bytes sparse(2240, 0);
        Put(sparse, 0, 0x35434457);
        Put(sparse, 4, 5);
        Put(sparse, 136, 3);
        Put(sparse, 140, 68);
        Put(sparse, 144, 308);
        Put(sparse, 152, 0x919BE54E);
        Put(sparse, 156, 0x6FCC3191);
        Put(sparse, 160, 1);
        Put(sparse, 164, 10);
        Put(sparse, 172, 5);
        Put(sparse, 176, 68);
        Put(sparse, 180, 307);
        Put(sparse, 188, 68 * 24);
        Put(sparse, 200, 2);
        Put(sparse, 212, 2196);
        Put(sparse, 216, 2);
        Put(sparse, 224, 2204);
        Put(sparse, 228, 8);
        Put(sparse, 236, 2);
        Put(sparse, 240, 1);
        Put(sparse, 244, 1);
        Put(sparse, 252, 2240);
        Put(sparse, 256, 1);
        Put(sparse, 264, 2243);
        Put(sparse, 268, 4);
        Put(sparse, 276, 1);
        Put(sparse, 2188, 1);
        Put(sparse, 2192, 9);
        Put(sparse, 2204, 2);
        Put(sparse, 2208, 3);
        Put(sparse, 2212, 8);
        Put(sparse, 2216, 2);
        Put(sparse, 2220, 2196);
        sparse[2224] = 3;
        Put(sparse, 2226, 2199);
        sparse[2230] = 5;
        Put(sparse, 2232, 2);
        Put(sparse, 2236, 3);
        auto sparseRows = ReadItemSparsePrefix(sparse, 2257);
        if (sparseRows.Records.size() != 3 || sparseRows.ReadableCopies != 1 ||
            sparseRows.UnavailableRecords != 1 || sparseRows.ExternalIdMismatches != 0 ||
            sparseRows.Records[2].Id != 8 || sparseRows.Records[2].SourceId != 2 ||
            sparseRows.Records[2].Offset != 2196 || sparseRows.Records[2].Length != 3)
            throw std::runtime_error("ItemSparse variable directory fixture differs");

        auto rejectSparse = [&](Bytes const& bytes, std::size_t logicalSize = 2257)
        {
            try { (void)ReadItemSparsePrefix(bytes, logicalSize); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid ItemSparse catalog accepted");
        };
        auto badSparse = sparse;
        Put(badSparse, 156, 1);
        rejectSparse(badSparse);
        badSparse = sparse;
        Put(badSparse, 2208, 2);
        rejectSparse(badSparse);
        badSparse = sparse;
        Put(badSparse, 2216, 9);
        rejectSparse(badSparse);
        badSparse = sparse;
        Put(badSparse, 2226, 2198);
        rejectSparse(badSparse);
        badSparse = sparse;
        badSparse[2224] = 0;
        rejectSparse(badSparse);
        badSparse = sparse;
        Put(badSparse, 252, 2239);
        rejectSparse(badSparse);
        badSparse = sparse;
        Put(badSparse, 2188, 2);
        rejectSparse(badSparse);
        badSparse = sparse;
        badSparse.pop_back();
        rejectSparse(badSparse);
        rejectSparse(sparse, 2256);
        badSparse = sparse;
        Put(badSparse, 2236, 4);
        rejectSparse(badSparse);
        badSparse = sparse;
        Put(badSparse, 152, 1);
        rejectSparse(badSparse);
        bool genericSparseRejected = false;
        try { (void)ReadWdc5Prefix(sparse, 2257); }
        catch (std::runtime_error const&) { genericSparseRejected = true; }
        if (!genericSparseRejected)
            throw std::runtime_error("generic non-sparse reader accepted ItemSparse");

        Wdc5ItemSparseCatalog sparseFields{};
        sparseFields.TableHash = 0x919BE54E;
        sparseFields.LayoutHash = 0x6FCC3191;
        sparseFields.DataStart = 2500;
        sparseFields.CatalogOffset = 2808;
        sparseFields.Records = {{7, 7, 2500, 308}, {8, 7, 2500, 308}};
        Bytes fieldData(2808, 0);
        Put(fieldData, 200, 2);
        for (unsigned i = 35; i < 68; ++i)
            Put(fieldData, 284 + i * 4, i < 52 ? 16 : 24);

        fieldData[2500] = 'A';
        constexpr std::size_t numeric = 2506;
        Put(fieldData, numeric + 24, 10);
        Put(fieldData, numeric + 156, 0xFFFFFFFF);
        Put(fieldData, numeric + 160, 20);
        Put(fieldData, numeric + 168, 7);
        Put(fieldData, numeric + 172, 0xFFFFFFFF);
        fieldData[numeric + 276] = 5;
        fieldData[numeric + 278] = 6;
        fieldData[numeric + 280] = 25;
        fieldData[numeric + 282] = 0xFF;
        fieldData[numeric + 283] = 0xFF;
        fieldData[numeric + 293] = 1;
        fieldData[numeric + 295] = 16;
        fieldData[numeric + 298] = 0xFF;
        fieldData[numeric + 299] = 8;
        fieldData[numeric + 300] = 2;
        auto facts = DescribeItemSparseFields(fieldData, sparseFields);
        std::string expectedFacts = " source=7 strings=1,0,0,0,0 padding=0 stack=-1 maxCount=20 startQuest=10 "
            "requiredAbility=7 race0=4294967295 race1=0 skillRank=5 skill=6 itemLevel=25 classMask=65535 "
            "bonding=1 slots=16 requiredLevel=-1 inventory=8 quality=2\n";
        if (facts != "item_sparse_fields string_fields=5 numeric_bytes=302\nitemSparseFieldsID=7" + expectedFacts +
                "itemSparseFieldsID=8" + expectedFacts)
            throw std::runtime_error("ItemSparse variable fields fixture differs");

        auto rejectSparseFields = [&](Bytes const& bytes, Wdc5ItemSparseCatalog const& catalog)
        {
            try { (void)DescribeItemSparseFields(bytes, catalog); }
            catch (std::runtime_error const&) { return; }
            throw std::runtime_error("invalid ItemSparse field layout accepted");
        };
        auto invalidFieldData = fieldData;
        Put(invalidFieldData, 284 + 50 * 4, 24);
        rejectSparseFields(invalidFieldData, sparseFields);
        invalidFieldData = fieldData;
        for (std::size_t i = 2500; i < 2506; ++i)
            invalidFieldData[i] = 'B';

        rejectSparseFields(invalidFieldData, sparseFields);
        auto invalidFieldCatalog = sparseFields;
        invalidFieldCatalog.Records[0].Length = 306;
        rejectSparseFields(fieldData, invalidFieldCatalog);
        invalidFieldCatalog = sparseFields;
        invalidFieldCatalog.Records[1].SourceId = 10;
        rejectSparseFields(fieldData, invalidFieldCatalog);

        bool rejected = false;
        Put(inlineData, 156, 0);
        try
        {
            ReadWdc5(inlineData);
        }
        catch (std::runtime_error const&)
        {
            rejected = true;
        }

        if (!rejected)
            throw std::runtime_error("unknown inline ID layout accepted");

        std::cout << "WDC5 fixture, rejection cases, encrypted-tail and inline ID accounting passed\n";
        return 0;
    }
    catch (std::exception const& err)
    {
        std::cerr << err.what() << '\n';
        return 1;
    }
}
