/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Synthetic trust only.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "test_world_synthetic_auth.h"

using namespace Forever::World;
using namespace TestWorld;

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

void CheckIdentities()
{
    WorldIdentity const valid{101, 123, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57};
    std::array invalid{
        WorldIdentity{}, WorldIdentity{0, 123, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57},
        WorldIdentity{101, 0, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57},
        WorldIdentity{101, 123, 0x46010047, 2, 71619, 0x57696E, 0x783634, 0x576F57},
        WorldIdentity{101, 123, 0x46010046, 256, 71619, 0x57696E, 0x783634, 0x576F57},
        WorldIdentity{101, 123, 0x46010046, 2, 71500, 0x57696E, 0x783634, 0x576F57},
        WorldIdentity{101, 123, 0x46010046, 2, 71619, 0x57696E, 0x783634, 1}};
    for (auto const& identity : invalid)
    {
        SyntheticAuthority authority;
        authority.Identity = identity;
        ModernWorldAuthGate gate(Codes, 0, authority.Callback());
        auto challenge = Begin(gate);
        auto payload = SessionPayload(authority, challenge);
        Check(!gate.GetIdentity() && !gate.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, payload)) &&
            gate.GetState() == ModernWorldAuthGate::State::Closed && !gate.GetIdentity(),
            "invalid verifier identity became authenticated");
    }

    SyntheticAuthority a, b;
    a.Identity = valid;
    b.Identity = WorldIdentity{102, 124, 0x46010046, 3, 71619, 0x57696E, 0x783634, 0x576F5743};
    ModernWorldAuthGate first(Codes, 0, a.Callback()), second(Codes, 0, b.Callback());
    Check(!first.GetIdentity() && !second.GetIdentity(), "identity before challenge");
    auto ca = Begin(first), cb = Begin(second);
    Check(!first.GetIdentity() && !second.GetIdentity(), "identity before proof");
    Check(first.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, SessionPayload(a, ca))) &&
        second.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Session, SessionPayload(b, cb))),
        "independent valid identity proofs");
    Check(!first.GetIdentity() && !second.GetIdentity(), "identity before ACK");
    auto ack = EncodePlaintextFrame(Codes.Ack, {});
    Check(first.AcceptPlainFrame(*ack) && first.GetIdentity() == a.Identity && !second.GetIdentity(),
        "first ACK identity scope");
    Check(second.AcceptPlainFrame(*ack) && second.GetIdentity() == b.Identity &&
        first.GetIdentity() == a.Identity, "separate account identity leaked");
    first.Close();
    Check(!first.GetIdentity() && second.GetIdentity() == b.Identity, "closed identity leaked");
    second.Close();
    Check(!second.GetIdentity(), "second close identity leaked");
}

int main()
{
    try
    {
        SyntheticAuthority authority;
        CheckCodec(authority);
        CheckIdentities();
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
        Check(notice && gate.GetState() == ModernWorldAuthGate::State::AwaitAck && authority.Used && !gate.GetIdentity(),
            "verified session failed");
        auto decoded = DecodeFrame(*notice, Protection::Plaintext);
        Check(decoded.PlaintextOpcode == Codes.EnterEncrypted &&
            VerifySignature(authority.Signer.get(), decoded.Payload.subspan(4), signedData), "synthetic notice signature invalid");
        signedData[0] ^= 1;
        Check(!VerifySignature(authority.Signer.get(), decoded.Payload.subspan(4), signedData), "bad signed transcript accepted");

        auto ack = EncodePlaintextFrame(Codes.Ack, {});
        auto response = gate.AcceptPlainFrame(*ack);
        Check(response && response->empty() && gate.GetState() == ModernWorldAuthGate::State::Encrypted &&
            gate.GetIdentity() == authority.Identity,
            "explicit acknowledgement did not transition");
        RecordCipher sender(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 2);
        RecordCipher receiver(key, Direction::ServerToClient, RecordCipher::Mode::Open, 2);
        Bytes packet{1,2,3,4,0xA5};
        auto encrypted = sender.Seal(packet);
        Check(encrypted && gate.Open(*encrypted) == packet, "directional client counter");
        auto serverRecord = gate.Seal(packet);
        Check(serverRecord && receiver.Open(*serverRecord) == packet, "directional server counter");
        Check(!gate.Open(*encrypted) && gate.GetState() == ModernWorldAuthGate::State::Closed && !gate.GetIdentity(), "replay accepted");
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
        Check(!wrongAck.AcceptPlainFrame(*EncodePlaintextFrame(Codes.Ack, Bytes{1})) && !wrongAck.GetIdentity(),
            "nonempty ACK accepted or leaked identity");

        std::cout << "World auth codec, explicit synthetic one-time proof/signature, ACK and GCM gate passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
