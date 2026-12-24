/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_WORLD_CIPHER_H
#define AZEROTHFOREVER_MODERN_WORLD_CIPHER_H

#include "ModernWorldFrame.h"
#include <array>
#include <vector>

namespace Forever::World
{
// One directional record stream; create once after authenticated key establishment.
// The owner supplies the exact count of previously transmitted/received plaintext frames.
// Never reuse a key and direction with a reset counter.
class RecordCipher
{
public:
    using Key = std::array<std::uint8_t, 32>;
    using Bytes = std::vector<std::uint8_t>;
    enum class Mode { Seal, Open };

    RecordCipher(Key const& key, Direction direction, Mode mode, std::uint64_t firstCounter) noexcept;
    ~RecordCipher();
    RecordCipher(RecordCipher const&) = delete;
    RecordCipher& operator=(RecordCipher const&) = delete;

    // Returns a complete encrypted frame, or nullopt and permanently closes this stream.
    std::optional<Bytes> Seal(std::span<std::uint8_t const> plaintext);
    // Takes exactly one complete encrypted frame. Never returns unauthenticated plaintext.
    std::optional<Bytes> Open(std::span<std::uint8_t const> record);
    bool Failed() const noexcept { return _failed; }

private:
    std::array<std::uint8_t, 12> Nonce() const noexcept;
    std::optional<Bytes> Fail() noexcept;

    Key _key;
    Direction _direction;
    Mode _mode;
    std::uint64_t _counter;
    bool _failed = false;
};
}

#endif
