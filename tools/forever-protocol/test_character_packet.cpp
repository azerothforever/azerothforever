/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernCharacterPacket.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace Forever::World;

namespace
{
void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void GuidChecks()
{
    ModernGuid sparse{};
    sparse[0] = 0x12;
    sparse[7] = 0x34;
    sparse[8] = 0x56;
    sparse[15] = 0x78;
    std::vector<std::uint8_t> wire{0x81, 0x81, 0x12, 0x34, 0x56, 0x78};
    Check(EncodePackedGuid(sparse) == wire, "sparse GUID encoding");
    auto decoded = DecodePackedGuid(wire);
    Check(decoded && decoded->Value == sparse && decoded->Consumed == wire.size(), "sparse GUID decoding");
    wire.push_back(0xAA);
    Check(DecodePackedGuid(wire)->Consumed == 6, "GUID prefix consumption");
    for (std::size_t size = 0; size < 6; ++size)
        Check(!DecodePackedGuid(std::span(wire).first(size)), "truncated GUID accepted");

    ModernGuid full;
    full.fill(0xAB);
    std::vector<std::uint8_t> all(18, 0xAB);
    all[0] = all[1] = 0xFF;
    Check(EncodePackedGuid(full) == all && DecodePackedGuid(all)->Value == full, "full GUID mismatch");
    std::vector<std::uint8_t> empty{0, 0};
    Check(EncodePackedGuid({}) == empty && DecodePackedGuid(empty)->Value == ModernGuid{}, "empty GUID mismatch");
    Check(!DecodePackedGuid(std::array<std::uint8_t, 3>{1, 0, 1}), "missing type byte accepted");
    Check(!DecodePackedGuid(std::array<std::uint8_t, 3>{0, 0x80, 0}), "zero presence byte accepted");
    sparse.back() = 0;
    Check(!EncodePackedGuid(sparse), "invalid GUID encoded");
}

void CreateChecks()
{
    // 6-bit name length 3, template/trial on, NPE off, hardcore on, unknown=2, surname length 2.
    std::vector<std::uint8_t> wire{
        0x0F, 0x60, 0x80, 95, 11, 1,
        2, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 7, 0, 0, 0,
        'A', 'b', 'c', 'D', 'e', 0xFE, 0xFF, 0xFF, 0xFF,
        9, 0, 0, 0, 8, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0};
    auto result = DecodeCharacterCreate(wire);
    Check(result && result->Name == "Abc" && result->Surname == "De" && result->Race == 95 &&
        result->Class == 11 && result->Sex == 1 && result->TrialBoost && !result->UseNpe &&
        result->HardcoreSelfFound && result->UnknownFlags == 2 && result->Unknown == -1 &&
        result->Season == 7 && result->Template == -2 &&
        result->Customizations == std::vector<CustomizationChoice>{{9, 8}, {3, 4}}, "create vector mismatch");
    for (std::size_t size = 0; size < wire.size(); ++size)
        Check(!DecodeCharacterCreate(std::span(wire).first(size)), "truncated create accepted");

    auto bad = wire;
    bad[2] |= 1;
    Check(!DecodeCharacterCreate(bad), "nonzero alignment accepted");
    bad = wire;
    bad[6] = 251;
    Check(!DecodeCharacterCreate(bad), "oversized customization count accepted");
    bad = wire;
    bad[35] = 9;
    Check(!DecodeCharacterCreate(bad), "duplicate customization option accepted");
    bad = wire;
    bad[18] = 0;
    Check(!DecodeCharacterCreate(bad), "embedded NUL accepted");
    bad = wire;
    bad.push_back(0);
    Check(!DecodeCharacterCreate(bad), "trailing create data accepted");

    std::vector<std::uint8_t> minimal{
        4, 0x80, 0, 1, 1, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 'X'};
    result = DecodeCharacterCreate(minimal);
    Check(result && result->Name == "X" && result->Surname.empty() && result->UseNpe &&
        !result->Template && result->Customizations.empty(), "minimal create mismatch");
    minimal[0] = 0;
    Check(!DecodeCharacterCreate(minimal), "empty name accepted");
}

void LoginChecks()
{
    std::vector<std::uint8_t> wire{1, 0x80, 0x12, 0x78, 0, 0, 0xC8, 0x42, 0x80};
    auto result = DecodePlayerLogin(wire);
    Check(result && result->Guid[0] == 0x12 && result->Guid[15] == 0x78 &&
        result->FarClip == 100.0f && result->Rpe, "player login vector mismatch");
    for (std::size_t size = 0; size < wire.size(); ++size)
        Check(!DecodePlayerLogin(std::span(wire).first(size)), "truncated login accepted");

    wire.back() = 1;
    Check(!DecodePlayerLogin(wire), "login padding accepted");
    wire.back() = 0;
    wire[6] = 0xC0;
    wire[7] = 0x7F;
    Check(!DecodePlayerLogin(wire), "NaN far clip accepted");
    Check(!DecodePlayerLogin(std::array<std::uint8_t, 7>{0, 0, 0, 0, 0, 0, 0}), "null login GUID accepted");
}
}

int main()
{
    try
    {
        GuidChecks();
        CreateChecks();
        LoginChecks();
        Check(DecodeCharacterListRequest({}) && !DecodeCharacterListRequest(std::array<std::uint8_t, 1>{0}),
            "invalid enumeration request accepted");
        auto failed = EncodeCharacterListUnavailable();
        Check(failed.size() == 30 && std::all_of(failed.begin(), failed.end(), [](auto b) { return b == 0; }),
            "unavailable enumeration result reported success");
        std::cout << "Modern character candidate packet vectors and malformed input rejected\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
