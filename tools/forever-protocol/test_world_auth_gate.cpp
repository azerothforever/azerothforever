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

using namespace Forever::World;
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using Key = RecordCipher::Key;
using View = std::span<Byte const>;

// Explicit synthetic opcode profile, not validated live-client values.
constexpr WorldAuthOpcodes Codes{0x4C0000, 0x440001, 0x4C0001, 0x440005};

void Check(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

void AppendLE(Bytes& bytes, std::uint64_t value, std::size_t n)
{
    for (std::size_t i = 0; i < n; ++i)
        bytes.push_back(Byte(value >> (8 * i)));
}

Key Mac(Key const& secret, View data, char purpose)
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

Pkey GenerateSigner()
{
    PkeyContext context(EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY* key = nullptr;
    Check(context && EVP_PKEY_keygen_init(context.get()) == 1 && EVP_PKEY_keygen(context.get(), &key) == 1,
        "synthetic signer generation");
    return Pkey(key, EVP_PKEY_free);
}

Bytes Sign(EVP_PKEY* signer, View data)
{
    DigestContext context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    Bytes result(64);
    std::size_t size = result.size();
    Check(context && EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, signer) == 1 &&
        EVP_DigestSign(context.get(), result.data(), &size, data.data(), data.size()) == 1 && size == result.size(),
        "synthetic signing");
    return result;
}

bool VerifySignature(EVP_PKEY* signer, View signature, View data)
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

Bytes Transcript(AuthChallenge const& challenge, AuthSessionView const& request)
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
        VerifiedWorldAuth result(key, std::move(notice));
        OPENSSL_cleanse(key.data(), key.size());
        return result;
    }

    ModernWorldAuthGate::Verifier Callback()
    {
        return [this](AuthChallenge const& challenge, AuthSessionView const& request) { return Verify(challenge, request); };
    }
};

View ClientGreeting()
{
    auto text = GreetingText(Direction::ClientToServer);
    return {reinterpret_cast<Byte const*>(text.data()), text.size()};
}

AuthChallenge Begin(ModernWorldAuthGate& gate)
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

Bytes SessionPayload(SyntheticAuthority const& server, AuthChallenge const& challenge, std::uint32_t realm = 70)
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

void CheckCodec(SyntheticAuthority const& authority)
{
    AuthChallenge challenge;
    for (std::size_t i = 0; i < 32; ++i)
    {
        challenge.DosChallenge[i] = Byte(i);
        challenge.ServerChallenge[i] = Byte(100 + i);
    }
    challenge.DosZeroBits = 7;
    auto encoded = EncodeAuthChallenge(challenge);
    Check(encoded.size() == 65 && encoded.front() == 0 && encoded[31] == 31 &&
        encoded[32] == 100 && encoded[63] == 131 && encoded[64] == 7, "independent challenge layout");
    auto payload = SessionPayload(authority, challenge);
    for (std::size_t i = 0; i < payload.size(); ++i)
        Check(!DecodeAuthSession(View(payload).first(i)), "truncated session accepted");
    auto bad = payload; bad.push_back(0);
    Check(!DecodeAuthSession(bad), "trailing session accepted");
    bad = payload; bad[76] = 0x81;
    Check(!DecodeAuthSession(bad), "nonzero auth padding accepted");
    bad = payload; bad[8] = 0; bad[9] = 1;
    Check(!DecodeAuthSession(bad), "invalid packed region accepted");
    bad = payload; std::fill(bad.begin() + 77, bad.begin() + 81, 0);
    Check(!DecodeAuthSession(bad), "empty ticket accepted");
    bad = payload; bad[77] = 0xFF; bad[78] = 0xFF;
    Check(!DecodeAuthSession(bad), "oversize ticket accepted");
    Check(!EncodePlaintextFrame(0, payload), "zero opcode");
    Check(!EncodePlaintextFrame(1, Bytes(NormalPayloadLimit - 4)), "oversize plaintext");
}

int main()
{
    try
    {
        SyntheticAuthority authority;
        CheckCodec(authority);
        bool refused = false;
        try { ModernWorldAuthGate invalid(Codes, 0, {}); }
        catch (std::invalid_argument const&) { refused = true; }
        Check(refused, "missing verifier allowed");
        ModernWorldAuthGate badGreeting(Codes, 0, authority.Callback());
        Check(!badGreeting.AcceptGreeting(View(ClientGreeting()).first(3)) &&
            badGreeting.GetState() == ModernWorldAuthGate::State::Closed, "wrong greeting allowed");
        ModernWorldAuthGate wrongProof(Codes, 0, authority.Callback());
        auto challenge = Begin(wrongProof);
        auto badProof = SessionPayload(authority, challenge);
        badProof[52] ^= 1;
        Check(!wrongProof.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, badProof)) && !authority.Used,
            "wrong proof authenticated or consumed grant");
        ModernWorldAuthGate wrongRealm(Codes, 0, authority.Callback());
        challenge = Begin(wrongRealm);
        auto badRealm = SessionPayload(authority, challenge, 71);
        Check(!wrongRealm.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, badRealm)) && !authority.Used,
            "wrong realm authenticated");

        ModernWorldAuthGate gate(Codes, 0, authority.Callback());
        challenge = Begin(gate);
        auto payload = SessionPayload(authority, challenge);
        auto transcript = Transcript(challenge, *DecodeAuthSession(payload));
        auto key = Mac(authority.Secret, transcript, 'K');
        auto signedData = Mac(key, transcript, 'S');
        auto notice = gate.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, payload));
        Check(notice && gate.GetState() == ModernWorldAuthGate::State::AwaitAck && authority.Used,
            "verified session failed");
        auto decoded = DecodeFrame(*notice, Protection::Plaintext);
        Check(decoded.PlaintextOpcode == Codes.EnterEncrypted &&
            VerifySignature(authority.Signer.get(), decoded.Payload.subspan(4), signedData), "synthetic notice signature invalid");
        signedData[0] ^= 1;
        Check(!VerifySignature(authority.Signer.get(), decoded.Payload.subspan(4), signedData), "bad signed transcript accepted");

        auto ack = EncodePlaintextFrame(Codes.Ack, {});
        auto response = gate.AcceptPlainFrame(*ack);
        Check(response && response->empty() && gate.GetState() == ModernWorldAuthGate::State::Encrypted,
            "explicit acknowledgement did not transition");
        RecordCipher sender(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 2);
        RecordCipher receiver(key, Direction::ServerToClient, RecordCipher::Mode::Open, 2);
        Bytes packet{1,2,3,4,0xA5};
        auto encrypted = sender.Seal(packet);
        Check(encrypted && gate.Open(*encrypted) == packet, "directional client counter");
        auto serverRecord = gate.Seal(packet);
        Check(serverRecord && receiver.Open(*serverRecord) == packet, "directional server counter");
        Check(!gate.Open(*encrypted) && gate.GetState() == ModernWorldAuthGate::State::Closed, "replay accepted");
        OPENSSL_cleanse(key.data(), key.size());

        ModernWorldAuthGate replay(Codes, 0, authority.Callback());
        challenge = Begin(replay);
        auto freshProof = SessionPayload(authority, challenge);
        Check(!replay.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, freshProof)), "one-time grant reused");

        SyntheticAuthority other;
        ModernWorldAuthGate premature(Codes, 0, other.Callback());
        challenge = Begin(premature);
        payload = SessionPayload(other, challenge);
        Check(premature.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, payload)).has_value(), "second synthetic proof");
        Check(!premature.Seal(packet) && premature.GetState() == ModernWorldAuthGate::State::Closed,
            "record sent before ACK");
        SyntheticAuthority third;
        ModernWorldAuthGate wrongAck(Codes, 0, third.Callback());
        challenge = Begin(wrongAck);
        payload = SessionPayload(third, challenge);
        Check(wrongAck.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, payload)).has_value(), "third synthetic proof");
        Check(!wrongAck.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Ack, Bytes{1})), "nonempty ACK accepted");

        std::cout << "World auth codec, explicit synthetic one-time proof/signature, ACK and GCM gate passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
