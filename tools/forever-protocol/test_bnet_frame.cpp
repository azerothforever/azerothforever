/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BnetRpcFrame.h"
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace Forever::Bnet;
using Byte = std::uint8_t;
using Bytes = std::span<Byte const>;

void Check(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

std::vector<Byte> Packet(std::initializer_list<Byte> header, std::initializer_list<Byte> payload = {})
{
    std::vector<Byte> bytes = { Byte(header.size() >> 8), Byte(header.size()) };
    bytes.insert(bytes.end(), header);
    bytes.insert(bytes.end(), payload);
    return bytes;
}

void CheckInvalid(std::initializer_list<Byte> header)
{
    auto frame = DecodeRpcFrame(Packet(header));
    Check(frame.Status == FrameStatus::Invalid && !frame.Consumed && frame.Payload.empty(), "invalid header accepted");
}

int main()
{
    try
    {
        // Concrete wire fixture: service_id=0, method_id=1, token=300, size=3,
        // service_hash=fixed32 0x12345678; synthetic payload, no login data.
        auto request = Packet({ 0x08, 0, 0x10, 1, 0x18, 0xAC, 0x02, 0x28, 3,
            0x5D, 0x78, 0x56, 0x34, 0x12 }, { 0xAA, 0xBB, 0xCC });
        for (std::size_t i = 0; i < request.size(); ++i)
        {
            auto partial = DecodeRpcFrame(Bytes(request).first(i));
            std::size_t needed = i < 2 ? 2 : (i < request.size() - 3 ? request.size() - 3 : request.size());
            Check(partial.Status == FrameStatus::Incomplete && !partial.Consumed && partial.RequiredBytes == needed,
                "fragment consumed prematurely or requested wrong length");
        }
        auto frame = DecodeRpcFrame(request);
        Check(frame.Status == FrameStatus::Complete && frame.Consumed == request.size(), "request decode failed");
        Check(frame.Header.ServiceId == 0 && frame.Header.MethodId == 1 && frame.Header.Token == 300 &&
            frame.Header.ServiceHash == 0x12345678 && frame.Header.PayloadSize == 3 && !frame.Header.Status,
            "request routing fields differ");
        Check(frame.Payload.size() == 3 && frame.Payload[0] == 0xAA && frame.Payload.back() == 0xCC,
            "payload view differs");

        auto response = Packet({ 0x08, 0xFE, 1, 0x18, 9, 0x30, 0 });
        std::vector<Byte> joined = request;
        joined.insert(joined.end(), response.begin(), response.end());
        frame = DecodeRpcFrame(joined);
        Check(frame.Consumed == request.size(), "coalesced request consumed next frame");
        auto reply = DecodeRpcFrame(Bytes(joined).subspan(frame.Consumed));
        Check(reply.Status == FrameStatus::Complete && reply.Header.ServiceId == 0xFE && reply.Header.Token == 9 &&
            reply.Header.Status == 0 && !reply.Header.MethodId && reply.Payload.empty(), "response decode failed");

        auto unknown = Packet({ 0x08, 0, 0x18, 1, 0x20, 7, 0xB1, 1, 1, 2, 3, 4, 5, 6, 7, 8,
            0xBA, 1, 2, 'a', 'b', 0xC5, 1, 1, 2, 3, 4 });
        Check(DecodeRpcFrame(unknown).Status == FrameStatus::Complete, "valid unknown fields rejected");
        // Two-byte big-endian header length with a valid large unknown field (260 bytes).
        std::vector<Byte> longHeader = { 0x01, 0x0C, 0x08, 0, 0x18, 1, 0xBA, 1, 0x84, 2 };
        longHeader.resize(2 + 268, 0);
        Check(DecodeRpcFrame(Bytes(longHeader).first(269)).Status == FrameStatus::Incomplete,
            "long header fragment consumed");
        Check(DecodeRpcFrame(longHeader).Status == FrameStatus::Complete, "BE long header failed");
        auto cap = Packet({ 0x08, 0, 0x18, 1, 0x28, 0x80, 0x80, 0x40 });
        Check(DecodeRpcFrame(cap).Status == FrameStatus::Incomplete, "cap rejected before receiving payload");
        cap.resize(cap.size() + MaxRpcPayloadBytes);
        Check(DecodeRpcFrame(cap).Status == FrameStatus::Complete, "cap payload rejected");

        CheckInvalid({}); // zero-length header
        CheckInvalid({ 0x08, 0 }); // missing token
        CheckInvalid({ 0x18, 1 }); // missing service id
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x28, 0x81, 0x80, 0x40 }); // payload cap + 1
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x28, 0xFF, 0xFF, 0xFF, 0xFF, 0x10 }); // uint32 overflow
        CheckInvalid({ 0x08, 0, 0x18, 0x80 }); // truncated token
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x18, 2 }); // duplicate token
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x5D, 0x34, 0x12 }); // truncated fixed32
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x5A, 1, 1 }); // wrong service hash wire type
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x68, 0x80, 0x80, 0x80, 0x80, 0x80,
            0x80, 0x80, 0x80, 0x80, 2 }); // uint64 overflow
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x6A, 5, 1 }); // truncated unknown length-delimited
        CheckInvalid({ 0x08, 0, 0x18, 1, 0x6B }); // unsupported group
        CheckInvalid({ 0x08, 0, 0x18, 1, 0 }); // invalid field zero
        std::cout << "BNet RPC envelope: fragmentation, coalescing, routing, bounds and malformed input passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
