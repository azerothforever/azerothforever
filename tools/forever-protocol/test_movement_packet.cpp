/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernMovementPacket.h"
#include <algorithm>
#include <charconv>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

using namespace Forever::World;

namespace
{
void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

std::vector<std::uint8_t> Hex(std::string_view text)
{
    Check(text.size() % 2 == 0, "odd hex length");
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < text.size(); i += 2)
    {
        unsigned value = 0;
        auto [end, error] = std::from_chars(text.data() + i, text.data() + i + 2, value, 16);
        Check(error == std::errc{} && end == text.data() + i + 2, "bad hex");
        bytes.push_back(static_cast<std::uint8_t>(value));
    }
    return bytes;
}

constexpr std::string_view Basic = "01801278" "0100008000000000" "40302010"
    "0000a03f000020c0000070400000003f" "0000803e000080bf" "00000000" "07000000" "0000803f" "0000";
constexpr WorldInitialization Initial{1, {1.25f, -2.5f, 3.75f, 0.5f}, 17};

void Verify(std::span<std::uint8_t const> bytes, int mode)
{
    auto move = DecodeMovementCandidate(bytes);
    Check(move && move->Guid[0] == 0x12 && move->Guid[15] == 0x78 &&
        move->Flags == (mode == 2 ? 0x801ULL : 0x80000001ULL) && move->Time == 0x10203040 &&
        move->Position == Initial.Position && move->Pitch == 0.25f && move->StepUp == -1.0f &&
        move->MoveIndex == 7 && move->Gravity == 1.0f, "movement fields differ");
    Check(bool(move->Fall) == (mode != 0), "fall presence differs");
    if (move->Fall)
    {
        Check(move->Fall->Time == 123 && move->Fall->VerticalSpeed == -4.5f &&
            bool(move->Fall->Direction) == (mode == 2), "fall fields differ");
        if (move->Fall->Direction)
            Check(move->Fall->Direction->Sin == 0.5f && move->Fall->Direction->Cos == 0.75f &&
                move->Fall->Direction->HorizontalSpeed == 2.0f, "fall direction differs");
    }
    for (std::size_t n = 0; n < bytes.size(); ++n)
        Check(!DecodeMovementCandidate(bytes.first(n)), "truncated movement accepted");

    std::vector<std::uint8_t> trailing(bytes.begin(), bytes.end());
    trailing.push_back(0);
    Check(!DecodeMovementCandidate(trailing), "trailing movement accepted");
}

void Tests()
{
    auto basic = Hex(Basic);
    Verify(basic, 0);
    auto fall = basic;
    fall[52] = 0x20;
    auto noDirection = Hex("7b000000000090c000");
    fall.insert(fall.end(), noDirection.begin(), noDirection.end());
    Verify(fall, 1);
    auto directed = fall;
    directed[5] = 8;
    directed[7] = 0;
    directed[62] = 0x80;
    auto direction = Hex("0000003f0000403f00000040");
    directed.insert(directed.end(), direction.begin(), direction.end());
    Verify(directed, 2);

    for (auto [offset, value] : { std::pair{3, 0}, {4, 3}, {5, 0x10}, {8, 1}, {40, 1},
        {52, 0x80}, {52, 0x40}, {52, 0x10}, {52, 8}, {52, 4}, {52, 2}, {52, 1}, {53, 0x80}, {53, 1} })
    {
        auto invalid = basic;
        invalid[offset] = static_cast<std::uint8_t>(value);
        Check(!DecodeMovementCandidate(invalid), "invalid movement flag, GUID or optional field accepted");
    }
    for (unsigned offset : { 16, 20, 24, 28, 32, 36, 48 })
    {
        auto invalid = basic;
        invalid[offset] = invalid[offset + 1] = 0;
        invalid[offset + 2] = 0xC0;
        invalid[offset + 3] = 0x7F;
        Check(!DecodeMovementCandidate(invalid), "nonfinite movement accepted");
    }
    auto invalid = directed;
    invalid[62] = 0x81;
    Check(!DecodeMovementCandidate(invalid), "fall padding accepted");
    invalid = directed;
    invalid[62] = 0;
    Check(!DecodeMovementCandidate(invalid), "fall direction missing accepted");
    invalid = directed;
    invalid[72] = 0;
    invalid[73] = 0xC0;
    invalid[74] = 0x7F;
    Check(!DecodeMovementCandidate(invalid), "nonfinite fall accepted");

    auto mover = DecodeActiveMover(Hex("01801278"));
    Check(mover && (*mover)[0] == 0x12 && (*mover)[15] == 0x78, "active mover GUID mismatch");
    Check(!DecodeActiveMover(Hex("0000")) && !DecodeActiveMover(Hex("018012")) &&
        !DecodeActiveMover(Hex("0180127800")), "invalid active mover accepted");
    auto init = EncodeWorldInitialization(Initial);
    auto expected = Hex("010000000000a03f000020c0000070400000003f11000000");
    Check(init && std::equal(init->begin(), init->end(), expected.begin(), expected.end()), "initialization bytes differ");
    Check(!EncodeWorldInitialization({-1, Initial.Position, 0}) &&
        !EncodeWorldInitialization({1, {0, 0, 0, std::numeric_limits<float>::infinity()}, 0}),
        "invalid initialization encoded");
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc == 2 && std::string_view(argv[1]) == "--init")
        {
            auto result = EncodeWorldInitialization(Initial);
            Check(result.has_value(), "missing initialization bytes");
            for (auto byte : *result)
                std::cout << std::hex << std::setw(2) << std::setfill('0') << unsigned(byte);

            std::cout << '\n';
        }
        else if (argc == 3)
        {
            auto mode = std::string_view(argv[1]);
            Check(mode == "--basic" || mode == "--fall" || mode == "--direction", "unknown vector mode");
            Verify(Hex(argv[2]), mode == "--basic" ? 0 : mode == "--fall" ? 1 : 2);
        }
        else
        {
            Check(argc == 1, "unexpected arguments");
            Tests();
        }
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
