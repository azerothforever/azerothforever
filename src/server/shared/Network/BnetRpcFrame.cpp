/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BnetRpcFrame.h"
#include <limits>

namespace Forever::Bnet
{
namespace
{
using Bytes = std::span<std::uint8_t const>;

bool ReadVarint(Bytes& input, std::uint64_t& value) noexcept
{
    value = 0;
    for (unsigned shift = 0; shift < 64; shift += 7)
    {
        if (input.empty())
            return false;
        auto byte = input.front();
        input = input.subspan(1);
        if (shift == 63 && byte > 1)
            return false;
        value |= std::uint64_t(byte & 0x7F) << shift;
        if (!(byte & 0x80))
            return true;
    }
    return false;
}

bool ReadUint32(Bytes& input, std::uint32_t& value) noexcept
{
    std::uint64_t raw = 0;
    if (!ReadVarint(input, raw) || raw > std::numeric_limits<std::uint32_t>::max())
        return false;
    value = static_cast<std::uint32_t>(raw);
    return true;
}

bool SkipField(Bytes& input, unsigned wire) noexcept
{
    std::uint64_t size = 0;
    switch (wire)
    {
        case 0: return ReadVarint(input, size);
        case 1: size = 8; break;
        case 2: if (!ReadVarint(input, size)) return false; break;
        case 5: size = 4; break;
        default: return false;
    }
    if (size > input.size())
        return false;
    input = input.subspan(static_cast<std::size_t>(size));
    return true;
}

// Reference: Karrz1/ForeverCore 719197e, rpc_types.pb.h Header wire fields.
// Only the envelope's routing fields are interpreted here, never service messages.
bool DecodeHeader(Bytes input, RpcHeader& header) noexcept
{
    constexpr std::uint32_t required = (1U << 1) | (1U << 3);
    constexpr std::uint32_t known = required | (1U << 2) | (1U << 5) | (1U << 6) | (1U << 11);
    std::uint32_t seen = 0;
    while (!input.empty())
    {
        std::uint32_t key = 0;
        if (!ReadUint32(input, key) || key < 8)
            return false;
        unsigned field = key >> 3;
        unsigned wire = key & 7;
        if (field >= 32 || !(known & (1U << field)))
        {
            if (!SkipField(input, wire))
                return false;
            continue;
        }
        std::uint32_t bit = 1U << field;
        if (seen & bit)
            return false;
        seen |= bit;
        std::uint32_t value = 0;
        if (field == 11)
        {
            if (wire != 5 || input.size() < 4)
                return false;
            for (unsigned i = 0; i < 4; ++i)
                value |= std::uint32_t(input[i]) << (8 * i);
            input = input.subspan(4);
        }
        else if (wire != 0 || !ReadUint32(input, value))
            return false;
        switch (field)
        {
            case 1: header.ServiceId = value; break;
            case 2: header.MethodId = value; break;
            case 3: header.Token = value; break;
            case 5: header.PayloadSize = value; break;
            case 6: header.Status = value; break;
            case 11: header.ServiceHash = value; break;
        }
    }
    return (seen & required) == required && header.PayloadSize <= MaxRpcPayloadBytes;
}
}

RpcFrame DecodeRpcFrame(Bytes input) noexcept
{
    if (input.size() < 2)
        return {};
    std::size_t headerSize = (std::size_t(input[0]) << 8) | input[1];
    if (!headerSize)
        return { FrameStatus::Invalid, {}, {}, 0, 0 };
    if (input.size() < 2 + headerSize)
        return { FrameStatus::Incomplete, {}, {}, 0, 2 + headerSize };
    RpcHeader header;
    if (!DecodeHeader(input.subspan(2, headerSize), header))
        return { FrameStatus::Invalid, {}, {}, 0, 0 };
    std::size_t offset = 2 + headerSize;
    if (header.PayloadSize > input.size() - offset)
        return { FrameStatus::Incomplete, {}, {}, 0, offset + header.PayloadSize };
    return { FrameStatus::Complete, header, input.subspan(offset, header.PayloadSize), offset + header.PayloadSize, 0 };
}
}
