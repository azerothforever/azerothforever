/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_WORLD_AUTH_GATE_H
#define AZEROTHFOREVER_MODERN_WORLD_AUTH_GATE_H

#include "../Realms/WorldIdentity.h"
#include "ModernWorldAuthPacket.h"
#include "ModernWorldCipher.h"
#include <functional>
#include <memory>
#include <optional>

namespace Forever::World
{
struct WorldAuthOpcodes
{
    std::uint32_t Challenge;
    std::uint32_t Session;
    std::uint32_t EnterEncrypted;
    std::uint32_t Ack;
};

// Only a legitimate verifier may produce a fresh key and signed notification payload.
// Move-only; key is wiped on destruction and move.
struct VerifiedWorldAuth
{
    VerifiedWorldAuth(RecordCipher::Key const& key, RecordCipher::Bytes notice, WorldIdentity identity);
    ~VerifiedWorldAuth();
    VerifiedWorldAuth(VerifiedWorldAuth const&) = delete;
    VerifiedWorldAuth& operator=(VerifiedWorldAuth const&) = delete;
    VerifiedWorldAuth(VerifiedWorldAuth&& other) noexcept;
    VerifiedWorldAuth& operator=(VerifiedWorldAuth&&) = delete;

    RecordCipher::Key Key;
    RecordCipher::Bytes SignedNotice;
    WorldIdentity Identity;
};

// Transport-independent, one per TCP connection. No real verifier/key/signer is supplied by this class.
// Inputs contain exactly one greeting or complete frame, already bounded by the transport.
class ModernWorldAuthGate
{
public:
    using Bytes = RecordCipher::Bytes;
    using Verifier = std::function<std::optional<VerifiedWorldAuth>(AuthChallenge const&, AuthSessionView const&)>;
    enum class State { AwaitGreeting, AwaitSession, AwaitAck, Encrypted, Closed };

    ModernWorldAuthGate(WorldAuthOpcodes opcodes, std::uint8_t dosZeroBits, Verifier verifier);
    ~ModernWorldAuthGate();
    ModernWorldAuthGate(ModernWorldAuthGate const&) = delete;
    ModernWorldAuthGate& operator=(ModernWorldAuthGate const&) = delete;

    State GetState() const noexcept { return _state; }
    // Exposed as a copy only after authenticated encryption has been acknowledged.
    std::optional<WorldIdentity> GetIdentity() const noexcept;
    std::optional<Bytes> AcceptGreeting(std::span<std::uint8_t const> greeting);
    // Returns challenge-verified signed notification, or engaged empty after ACK.
    std::optional<Bytes> AcceptPlainFrame(std::span<std::uint8_t const> frame);
    std::optional<Bytes> Open(std::span<std::uint8_t const> record);
    std::optional<Bytes> Seal(std::span<std::uint8_t const> plaintext);
    void Close() noexcept;

private:
    std::optional<Bytes> Fail() noexcept;

    WorldAuthOpcodes _opcodes;
    std::uint8_t _dosZeroBits;
    Verifier _verifier;
    State _state = State::AwaitGreeting;
    AuthChallenge _challenge{};
    RecordCipher::Key _pendingKey{};
    std::optional<WorldIdentity> _identity;
    std::uint64_t _sentPlain = 0;
    std::uint64_t _receivedPlain = 0;
    std::unique_ptr<RecordCipher> _sender;
    std::unique_ptr<RecordCipher> _receiver;
};
}

#endif
