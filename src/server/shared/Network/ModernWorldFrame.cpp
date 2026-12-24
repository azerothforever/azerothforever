/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldFrame.h"
#include <algorithm>

namespace Forever::World
{
namespace
{
std::uint32_t ReadLittleEndian(std::span<std::uint8_t const> bytes) noexcept
{
    return std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8)
        | (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24);
}
}

std::string_view GreetingText(Direction direction) noexcept
{
    return direction == Direction::ClientToServer
        ? "WORLD OF WARCRAFT CONNECTION - CLIENT TO SERVER - V2\n"
        : "WORLD OF WARCRAFT CONNECTION - SERVER TO CLIENT - V2\n";
}

Greeting DecodeGreeting(std::span<std::uint8_t const> input, Direction direction) noexcept
{
    auto expected = GreetingText(direction);
    auto length = std::min(input.size(), expected.size());
    if (!std::equal(input.begin(), input.begin() + length, expected.begin()))
        return { DecodeStatus::Invalid, 0, expected.size() };
    if (input.size() < expected.size())
        return { DecodeStatus::Incomplete, 0, expected.size() };
    return { DecodeStatus::Complete, expected.size(), expected.size() };
}

Frame DecodeFrame(std::span<std::uint8_t const> input, Protection protection) noexcept
{
    Frame frame;
    if (input.size() < HeaderBytes)
        return frame;

    std::uint32_t size = ReadLittleEndian(input.first(4));
    auto tag = input.subspan(4, TagBytes);
    if (size < OpcodeBytes || size >= NormalPayloadLimit ||
        (protection == Protection::Plaintext && std::any_of(tag.begin(), tag.end(),
            [](std::uint8_t b) { return b != 0; })))
    {
        frame.Status = DecodeStatus::Invalid;
        return frame;
    }

    frame.RequiredBytes = HeaderBytes + size;
    if (input.size() < frame.RequiredBytes)
        return frame;

    frame.Status = DecodeStatus::Complete;
    frame.Consumed = frame.RequiredBytes;
    frame.Tag = tag;
    frame.Payload = input.subspan(HeaderBytes, size);
    if (protection == Protection::Plaintext)
        frame.PlaintextOpcode = ReadLittleEndian(frame.Payload.first(OpcodeBytes));
    return frame;
}
}
