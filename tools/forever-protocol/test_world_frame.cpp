/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldFrame.h"
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace Forever::World;
using Byte = std::uint8_t;
using Bytes = std::span<Byte const>;

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

std::vector<Byte> Packet(std::uint32_t size)
{
    std::vector<Byte> result(HeaderBytes + size);
    for (std::size_t i = 0; i < 4; ++i)
        result[i] = Byte(size >> (8 * i));
    return result;
}

int main()
{
    try
    {
        std::string_view greeting = "WORLD OF WARCRAFT CONNECTION - CLIENT TO SERVER - V2\n";
        std::vector<Byte> bytes(greeting.begin(), greeting.end());
        for (std::size_t i = 0; i < bytes.size(); ++i)
        {
            auto result = DecodeGreeting(Bytes(bytes).first(i), Direction::ClientToServer);
            Check(result.Status == DecodeStatus::Incomplete && !result.Consumed &&
                result.RequiredBytes == greeting.size(), "fragmented greeting rejected");
        }
        Check(DecodeGreeting(bytes, Direction::ServerToClient).Status == DecodeStatus::Invalid, "wrong direction accepted");
        auto packet = Packet(6);
        packet[16] = 0x78; packet[17] = 0x56; packet[18] = 0x34; packet[19] = 0x12;
        packet[20] = 0xAA; packet[21] = 0xBB;
        bytes.insert(bytes.end(), packet.begin(), packet.end());
        auto first = DecodeGreeting(bytes, Direction::ClientToServer);
        Check(first.Status == DecodeStatus::Complete && first.Consumed == greeting.size(), "coalesced greeting");
        Check(DecodeFrame(Bytes(bytes).subspan(first.Consumed), Protection::Plaintext).PlaintextOpcode ==
            0x12345678u, "greeting and packet");
        for (std::size_t i = 0; i < packet.size(); ++i)
        {
            auto partial = DecodeFrame(Bytes(packet).first(i), Protection::Plaintext);
            Check(partial.Status == DecodeStatus::Incomplete && !partial.Consumed &&
                partial.Payload.empty() && !partial.PlaintextOpcode &&
                partial.RequiredBytes == (i < HeaderBytes ? HeaderBytes : packet.size()), "partial frame");
        }
        auto frame = DecodeFrame(packet, Protection::Plaintext);
        Check(frame.Status == DecodeStatus::Complete && frame.Consumed == packet.size() &&
            frame.Payload.size() == 6 && frame.Tag.size() == TagBytes &&
            frame.PlaintextOpcode == 0x12345678u && frame.Payload[5] == 0xBB, "little endian fields");
        auto joined = packet;
        joined.insert(joined.end(), packet.begin(), packet.end());
        frame = DecodeFrame(joined, Protection::Plaintext);
        Check(frame.Consumed == packet.size() &&
            DecodeFrame(Bytes(joined).subspan(frame.Consumed), Protection::Plaintext).Consumed == packet.size(),
            "coalesced frames");
        packet[4] = 0xAA;
        Check(DecodeFrame(packet, Protection::Plaintext).Status == DecodeStatus::Invalid, "nonzero preauth tag");
        frame = DecodeFrame(packet, Protection::Encrypted);
        Check(frame.Status == DecodeStatus::Complete && !frame.PlaintextOpcode && frame.Tag[0] == 0xAA,
            "encrypted payload exposed as opcode");
        packet[4] = 0;
        Check(!DecodeFrame(packet, Protection::Encrypted).PlaintextOpcode, "zero tag must not downgrade");
        for (std::uint32_t size : { 0u, 1u, 3u, NormalPayloadLimit, 0xFFFFFFFFu })
        {
            auto invalid = Packet(0);
            for (std::size_t i = 0; i < 4; ++i)
                invalid[i] = Byte(size >> (8 * i));
            auto result = DecodeFrame(invalid, Protection::Plaintext);
            Check(result.Status == DecodeStatus::Invalid && !result.Consumed && result.Payload.empty(), "invalid length");
        }
        Check(DecodeFrame(Packet(4), Protection::Plaintext).Status == DecodeStatus::Complete, "minimum frame");
        Check(DecodeFrame(Packet(NormalPayloadLimit - 1), Protection::Plaintext).Status == DecodeStatus::Complete,
            "maximum frame");
        bytes[0] = 'X';
        Check(DecodeGreeting(bytes, Direction::ClientToServer).Status == DecodeStatus::Invalid, "malformed greeting");
        std::cout << "Modern world greeting and framing checks passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
