/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldCipher.h"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace Forever::World;

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

int main()
{
    try
    {
        RecordCipher::Key key{};
        for (std::size_t i = 0; i < key.size(); ++i)
            key[i] = static_cast<std::uint8_t>(i);
        RecordCipher::Bytes plain = { 0x78, 0x56, 0x34, 0x12, 0xAA, 0xBB };
        // Independent Python cryptography AESGCM fixtures, no AAD, nonce=LE64(3)||direction.
        RecordCipher::Bytes client = { 6, 0, 0, 0, 0x64, 0x86, 0xE9, 0x1B, 0xF8, 0x7E, 0xF7,
            0x77, 0x7D, 0x23, 0xE3, 0x7C, 0xD7, 0x4B, 0xAE, 0xFA, 0xE9, 0xC5 };
        RecordCipher::Bytes server = { 6, 0, 0, 0, 0xEE, 0x75, 0x98, 0xE9, 0xE8, 0x03, 0xCD,
            0xF1, 0xCE, 0x51, 0xF4, 0x96, 0x18, 0x8E, 0x45, 0x68, 0x7A, 0xAA };
        RecordCipher clientSeal(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 3);
        RecordCipher serverSeal(key, Direction::ServerToClient, RecordCipher::Mode::Seal, 3);
        Check(clientSeal.Seal(plain) == client, "client independent fixture");
        Check(serverSeal.Seal(plain) == server, "server independent fixture");
        RecordCipher clientOpen(key, Direction::ClientToServer, RecordCipher::Mode::Open, 3);
        Check(clientOpen.Open(client) == plain, "client decrypt");
        auto next = clientSeal.Seal(plain);
        Check(next && *next != client && clientOpen.Open(*next) == plain, "counter increment");
        Check(!clientOpen.Open(client) && clientOpen.Failed(), "replay accepted");
        Check(!clientOpen.Open(*clientSeal.Seal(plain)), "failed stream reused");

        RecordCipher serverOpen(key, Direction::ServerToClient, RecordCipher::Mode::Open, 3);
        Check(serverOpen.Open(server) == plain, "server decrypt");
        RecordCipher wrongDirection(key, Direction::ServerToClient, RecordCipher::Mode::Open, 3);
        Check(!wrongDirection.Open(client), "direction confusion");
        RecordCipher wrongCounter(key, Direction::ClientToServer, RecordCipher::Mode::Open, 4);
        Check(!wrongCounter.Open(client), "counter mismatch");
        auto wrongKey = key; wrongKey[0] ^= 1;
        RecordCipher wrongKeyOpen(wrongKey, Direction::ClientToServer, RecordCipher::Mode::Open, 3);
        Check(!wrongKeyOpen.Open(client), "wrong key");
        for (std::size_t index : {std::size_t(4), std::size_t(16)})
        {
            auto corrupted = client; corrupted[index] ^= 1;
            RecordCipher open(key, Direction::ClientToServer, RecordCipher::Mode::Open, 3);
            Check(!open.Open(corrupted) && open.Failed() && !open.Open(client), "tampering or retry");
        }
        auto malformed = client; malformed.push_back(0);
        RecordCipher exact(key, Direction::ClientToServer, RecordCipher::Mode::Open, 3);
        Check(!exact.Open(malformed), "trailing bytes");
        RecordCipher overflow(key, Direction::ClientToServer, RecordCipher::Mode::Seal,
            std::numeric_limits<std::uint64_t>::max());
        Check(!overflow.Seal(plain) && overflow.Failed(), "counter overflow");
        RecordCipher badSize(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 0);
        Check(!badSize.Seal(std::span(plain).first(3)), "short payload");
        RecordCipher maxSeal(key, Direction::ServerToClient, RecordCipher::Mode::Seal, 10);
        RecordCipher maxOpen(key, Direction::ServerToClient, RecordCipher::Mode::Open, 10);
        RecordCipher::Bytes maxPayload(NormalPayloadLimit - 1, 0xA5);
        auto maxRecord = maxSeal.Seal(maxPayload);
        Check(maxRecord && maxOpen.Open(*maxRecord) == maxPayload, "maximum payload");
        maxPayload.push_back(0);
        Check(!maxSeal.Seal(maxPayload) && maxSeal.Failed(), "oversized payload");
        std::cout << "Modern world GCM vectors and record rejection passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
