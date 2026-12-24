/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_WORLD_FRAME_H
#define AZEROTHFOREVER_MODERN_WORLD_FRAME_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Forever::World
{
inline constexpr std::size_t HeaderBytes = 16;
inline constexpr std::size_t TagBytes = 12;
inline constexpr std::size_t OpcodeBytes = 4;
inline constexpr std::uint32_t NormalPayloadLimit = 0x10000; // exclusive

enum class DecodeStatus { Incomplete, Invalid, Complete };
enum class Direction { ClientToServer, ServerToClient };
enum class Protection { Plaintext, Encrypted };

struct Greeting
{
    DecodeStatus Status = DecodeStatus::Incomplete;
    std::size_t Consumed = 0;
    std::size_t RequiredBytes = 0;
};

struct Frame
{
    DecodeStatus Status = DecodeStatus::Incomplete;
    std::span<std::uint8_t const> Tag;
    std::span<std::uint8_t const> Payload;
    std::optional<std::uint32_t> PlaintextOpcode;
    std::size_t Consumed = 0;
    std::size_t RequiredBytes = HeaderBytes;
};

std::string_view GreetingText(Direction direction) noexcept;
Greeting DecodeGreeting(std::span<std::uint8_t const> input, Direction direction) noexcept;

// Protection is the caller's authenticated connection state, never inferred from the tag.
// Views borrow the input. On Invalid close, on Incomplete retain at most RequiredBytes.
Frame DecodeFrame(std::span<std::uint8_t const> input, Protection protection) noexcept;
}

#endif
