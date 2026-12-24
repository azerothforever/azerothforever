/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_RPC_FRAME_H
#define AZEROTHFOREVER_BNET_RPC_FRAME_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Forever::Bnet
{
inline constexpr std::uint32_t MaxRpcPayloadBytes = 0x100000;

enum class FrameStatus { Incomplete, Invalid, Complete };

struct RpcHeader
{
    std::uint32_t ServiceId = 0;
    std::uint32_t Token = 0;
    std::uint32_t PayloadSize = 0;
    std::optional<std::uint32_t> MethodId;
    std::optional<std::uint32_t> Status;
    std::optional<std::uint32_t> ServiceHash;
};

struct RpcFrame
{
    FrameStatus Status = FrameStatus::Incomplete;
    RpcHeader Header;
    std::span<std::uint8_t const> Payload;
    std::size_t Consumed = 0;
    std::size_t RequiredBytes = 2;
};

// The payload view is valid only while the caller's input buffer is alive and unchanged.
// No bytes are consumed for incomplete or invalid input. Close the connection on Invalid.
RpcFrame DecodeRpcFrame(std::span<std::uint8_t const> input) noexcept;
}

#endif
