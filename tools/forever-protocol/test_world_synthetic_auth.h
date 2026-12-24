/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Synthetic trust fixture only; never real 71619 authentication or a production verifier.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldAuthGate.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>


#ifndef AZEROTHFOREVER_TEST_WORLD_SYNTHETIC_AUTH_H
#define AZEROTHFOREVER_TEST_WORLD_SYNTHETIC_AUTH_H

namespace TestWorld
{
using namespace Forever::World;
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using Key = RecordCipher::Key;
using View = std::span<Byte const>;

// Explicit synthetic opcode profile, not validated live-client values.
inline constexpr WorldAuthOpcodes Codes{0x4C0000, 0x440001, 0x4C0001, 0x440005};

inline void Check(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

inline void AppendLE(Bytes& bytes, std::uint64_t value, std::size_t n)
{
    for (std::size_t i = 0; i < n; ++i)
        bytes.push_back(Byte(value >> (8 * i)));
}

inline Key Mac(Key const& secret, View data, char purpose)
{
    Bytes message{static_cast<Byte>(purpose)};
    message.insert(message.end(), data.begin(), data.end());
    Key digest{};
    unsigned length = 0;
    Check(HMAC(EVP_sha256(), secret.data(), static_cast<int>(secret.size()), message.data(), message.size(),
        digest.data(), &length) != nullptr && length == digest.size(), "synthetic HMAC");
    return digest;
}

using Pkey = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using PkeyContext = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
using DigestContext = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;

inline Pkey GenerateSigner()
{
    PkeyContext context(EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY* key = nullptr;
    Check(context && EVP_PKEY_keygen_init(context.get()) == 1 && EVP_PKEY_keygen(context.get(), &key) == 1,
        "synthetic signer generation");
    return Pkey(key, EVP_PKEY_free);
}

inline Bytes Sign(EVP_PKEY* signer, View data)
{
    DigestContext context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    Bytes result(64);
    std::size_t size = result.size();
    Check(context && EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, signer) == 1 &&
        EVP_DigestSign(context.get(), result.data(), &size, data.data(), data.size()) == 1 && size == result.size(),
        "synthetic signing");
    return result;
}

inline bool VerifySignature(EVP_PKEY* signer, View signature, View data)
{
    std::array<Byte,32> publicBytes{};
    std::size_t size = publicBytes.size();
    Check(EVP_PKEY_get_raw_public_key(signer, publicBytes.data(), &size) == 1 && size == publicBytes.size(),
        "synthetic signer public identity");
    Pkey publicKey(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, publicBytes.data(), size), EVP_PKEY_free);
    DigestContext context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    return publicKey && context && EVP_DigestVerifyInit(context.get(), nullptr, nullptr, nullptr, publicKey.get()) == 1 &&
        EVP_DigestVerify(context.get(), signature.data(), signature.size(), data.data(), data.size()) == 1;
}

inline Bytes Transcript(AuthChallenge const& challenge, AuthSessionView const& request)
{
    Bytes bytes(challenge.ServerChallenge.begin(), challenge.ServerChallenge.end());
    bytes.insert(bytes.end(), challenge.DosChallenge.begin(), challenge.DosChallenge.end());
    bytes.insert(bytes.end(), request.LocalChallenge.begin(), request.LocalChallenge.end());
    AppendLE(bytes, request.DosResponse, 8);
    AppendLE(bytes, request.Region, 4);
    AppendLE(bytes, request.Site, 4);
    AppendLE(bytes, request.Realm, 4);
    bytes.push_back(request.UseIPv6 ? 1 : 0);
    bytes.insert(bytes.end(), request.Ticket.begin(), request.Ticket.end());
    return bytes;
}

struct SyntheticAuthority
{
    WorldIdentity Identity{1, 2, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57};
    Key Secret{};
    Bytes Ticket = Bytes(20);
    bool Used = false;
    Pkey Signer = GenerateSigner();

    SyntheticAuthority()
    {
        Check(RAND_bytes(Secret.data(), static_cast<int>(Secret.size())) == 1 &&
            RAND_bytes(Ticket.data(), static_cast<int>(Ticket.size())) == 1, "synthetic grant RNG");
    }
    ~SyntheticAuthority() { OPENSSL_cleanse(Secret.data(), Secret.size()); }

    std::optional<VerifiedWorldAuth> Verify(AuthChallenge const& challenge, AuthSessionView const& request)
    {
        if (Used || request.Region != 70 || request.Site != 1 || request.Realm != 70 ||
            request.Ticket.size() != Ticket.size() ||
            CRYPTO_memcmp(request.Ticket.data(), Ticket.data(), Ticket.size()) != 0)
            return {};
        auto transcript = Transcript(challenge, request);
        auto digest = Mac(Secret, transcript, 'P');
        if (CRYPTO_memcmp(digest.data(), request.Digest.data(), request.Digest.size()) != 0)
            return {};
        Used = true;
        auto key = Mac(Secret, transcript, 'K');
        auto signedData = Mac(key, transcript, 'S');
        auto notice = Sign(Signer.get(), signedData);
        VerifiedWorldAuth result(key, std::move(notice), Identity);
        OPENSSL_cleanse(key.data(), key.size());
        return result;
    }

    ModernWorldAuthGate::Verifier Callback()
    {
        return [this](AuthChallenge const& challenge, AuthSessionView const& request) { return Verify(challenge, request); };
    }
};

inline View ClientGreeting()
{
    auto text = GreetingText(Direction::ClientToServer);
    return {reinterpret_cast<Byte const*>(text.data()), text.size()};
}

inline AuthChallenge Begin(ModernWorldAuthGate& gate)
{
    auto output = gate.AcceptGreeting(ClientGreeting());
    Check(output.has_value(), "challenge missing");
    auto decoded = DecodeFrame(*output, Protection::Plaintext);
    Check(decoded.PlaintextOpcode == Codes.Challenge && decoded.Payload.size() == 4 + ChallengePayloadBytes,
        "challenge wire size/order");
    AuthChallenge challenge;
    std::copy_n(decoded.Payload.begin() + 4, 32, challenge.DosChallenge.begin());
    std::copy_n(decoded.Payload.begin() + 36, 32, challenge.ServerChallenge.begin());
    challenge.DosZeroBits = decoded.Payload.back();
    return challenge;
}

inline Bytes SessionPayload(SyntheticAuthority const& server, AuthChallenge const& challenge, std::uint32_t realm = 70)
{
    Bytes payload;
    AppendLE(payload, 0x0102030405060708ULL, 8);
    AppendLE(payload, 70, 4); AppendLE(payload, 1, 4); AppendLE(payload, realm, 4);
    std::array<Byte,32> client{};
    Check(RAND_bytes(client.data(), static_cast<int>(client.size())) == 1, "synthetic client challenge");
    payload.insert(payload.end(), client.begin(), client.end());
    payload.resize(payload.size() + 24);
    payload.push_back(0x80);
    AppendLE(payload, server.Ticket.size(), 4);
    payload.insert(payload.end(), server.Ticket.begin(), server.Ticket.end());
    auto decoded = DecodeAuthSession(payload);
    Check(decoded && decoded->DosResponse == 0x0102030405060708ULL && decoded->UseIPv6 &&
        decoded->Ticket.size() == server.Ticket.size(), "independent auth packet fixture");
    auto transcript = Transcript(challenge, *decoded);
    auto proof = Mac(server.Secret, transcript, 'P');
    std::copy_n(proof.begin(), 24, payload.begin() + 52);
    return payload;
}

}

#endif
