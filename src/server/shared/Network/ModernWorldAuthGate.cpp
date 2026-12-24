/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldAuthGate.h"
#include <openssl/crypto.h>
#include <algorithm>
#include <stdexcept>

namespace Forever::World
{
VerifiedWorldAuth::VerifiedWorldAuth(RecordCipher::Key const& key, RecordCipher::Bytes notice,
    WorldIdentity identity)
    : Key(key), SignedNotice(std::move(notice)), Identity(identity)
{
}

VerifiedWorldAuth::~VerifiedWorldAuth()
{
    OPENSSL_cleanse(Key.data(), Key.size());
}

VerifiedWorldAuth::VerifiedWorldAuth(VerifiedWorldAuth&& other) noexcept
    : Key(other.Key), SignedNotice(std::move(other.SignedNotice)), Identity(other.Identity)
{
    OPENSSL_cleanse(other.Key.data(), other.Key.size());
    other.Identity = {};
}

ModernWorldAuthGate::ModernWorldAuthGate(WorldAuthOpcodes opcodes, std::uint8_t dosZeroBits, Verifier verifier)
    : _opcodes(opcodes), _dosZeroBits(dosZeroBits), _verifier(std::move(verifier))
{
    std::array ids{opcodes.Challenge, opcodes.Session, opcodes.EnterEncrypted, opcodes.Ack};
    std::sort(ids.begin(), ids.end());
    if (!ids.front() || std::adjacent_find(ids.begin(), ids.end()) != ids.end() || dosZeroBits > 32 || !_verifier)
        throw std::invalid_argument("World gate requires explicit opcode profile and authorized verifier");
}

ModernWorldAuthGate::~ModernWorldAuthGate()
{
    Close();
}

std::optional<WorldIdentity> ModernWorldAuthGate::GetIdentity() const noexcept
{
    return _state == State::Encrypted ? _identity : std::nullopt;
}

void ModernWorldAuthGate::Close() noexcept
{
    _state = State::Closed;
    _identity.reset();
    OPENSSL_cleanse(_pendingKey.data(), _pendingKey.size());
    _sender.reset();
    _receiver.reset();
    _verifier = nullptr;
}

std::optional<ModernWorldAuthGate::Bytes> ModernWorldAuthGate::Fail() noexcept
{
    Close();
    return {};
}

std::optional<ModernWorldAuthGate::Bytes> ModernWorldAuthGate::AcceptGreeting(std::span<std::uint8_t const> greeting)
{
    if (_state != State::AwaitGreeting)
        return Fail();
    auto decoded = DecodeGreeting(greeting, Direction::ClientToServer);
    if (decoded.Status != DecodeStatus::Complete || decoded.Consumed != greeting.size())
        return Fail();

    try
    {
        auto challenge = GenerateAuthChallenge(_dosZeroBits);
        if (!challenge)
            return Fail();
        _challenge = *challenge;
        auto payload = EncodeAuthChallenge(_challenge);
        auto result = EncodePlaintextFrame(_opcodes.Challenge, payload);
        if (!result)
            return Fail();
        ++_sentPlain;
        _state = State::AwaitSession;
        return result;
    }
    catch (...)
    {
        return Fail();
    }
}

std::optional<ModernWorldAuthGate::Bytes> ModernWorldAuthGate::AcceptPlainFrame(std::span<std::uint8_t const> input)
{
    if (_state != State::AwaitSession && _state != State::AwaitAck)
        return Fail();
    auto frame = DecodeFrame(input, Protection::Plaintext);
    if (frame.Status != DecodeStatus::Complete || frame.Consumed != input.size() || !frame.PlaintextOpcode)
        return Fail();

    if (_state == State::AwaitSession)
    {
        if (*frame.PlaintextOpcode != _opcodes.Session)
            return Fail();
        auto session = DecodeAuthSession(frame.Payload.subspan(OpcodeBytes));
        if (!session)
            return Fail();
        try
        {
            auto verified = _verifier(_challenge, *session);
            if (!verified || !ValidWorldIdentity(verified->Identity) ||
                !MatchesWorldRealm(verified->Identity, session->Region, session->Site, session->Realm) ||
                verified->SignedNotice.empty() ||
                std::all_of(verified->Key.begin(), verified->Key.end(), [](std::uint8_t b) { return b == 0; }))
                return Fail();
            auto notice = EncodePlaintextFrame(_opcodes.EnterEncrypted, verified->SignedNotice);
            if (!notice)
                return Fail();
            _pendingKey = verified->Key;
            _identity = verified->Identity;
            _verifier = nullptr;
            ++_receivedPlain;
            ++_sentPlain;
            _state = State::AwaitAck;
            return notice;
        }
        catch (...)
        {
            return Fail();
        }
    }

    if (!_identity || *frame.PlaintextOpcode != _opcodes.Ack || frame.Payload.size() != OpcodeBytes)
        return Fail();
    ++_receivedPlain;
    try
    {
        _sender = std::make_unique<RecordCipher>(_pendingKey, Direction::ServerToClient, RecordCipher::Mode::Seal, _sentPlain);
        _receiver = std::make_unique<RecordCipher>(_pendingKey, Direction::ClientToServer, RecordCipher::Mode::Open, _receivedPlain);
    }
    catch (...)
    {
        return Fail();
    }
    OPENSSL_cleanse(_pendingKey.data(), _pendingKey.size());
    _state = State::Encrypted;
    return Bytes{};
}

std::optional<ModernWorldAuthGate::Bytes> ModernWorldAuthGate::Open(std::span<std::uint8_t const> record)
{
    if (_state != State::Encrypted)
        return Fail();
    try
    {
        auto plaintext = _receiver->Open(record);
        if (!plaintext)
            return Fail();
        return plaintext;
    }
    catch (...) { return Fail(); }
}

std::optional<ModernWorldAuthGate::Bytes> ModernWorldAuthGate::Seal(std::span<std::uint8_t const> plaintext)
{
    if (_state != State::Encrypted)
        return Fail();
    try
    {
        auto record = _sender->Seal(plaintext);
        if (!record)
            return Fail();
        return record;
    }
    catch (...) { return Fail(); }
}
}
