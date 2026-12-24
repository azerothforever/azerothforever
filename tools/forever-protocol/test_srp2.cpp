/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Srp2.h"
#include "srp2_vectors.h"
#include <iostream>
#include <stdexcept>

using namespace Forever::Bnet::Srp2;

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

int Nibble(char digit)
{
    if (digit >= '0' && digit <= '9')
        return digit - '0';
    if (digit >= 'a' && digit <= 'f')
        return digit - 'a' + 10;
    throw std::runtime_error("Invalid test vector hex");
}

template <std::size_t Size>
std::array<std::uint8_t, Size> Hex(std::string_view text)
{
    Check(text.size() == Size * 2, "Invalid test vector width");
    std::array<std::uint8_t, Size> bytes{};
    for (std::size_t i = 0; i < Size; ++i)
        bytes[i] = static_cast<std::uint8_t>((Nibble(text[i * 2]) << 4) | Nibble(text[i * 2 + 1]));
    return bytes;
}

int main()
{
    try
    {
        for (auto const& vector : Srp2Vectors)
        {
            Check(UsernameDigest("SYNTHETIC@LOCAL") == vector.Username, "username digest differs");
            auto verifier = DeriveVerifier(vector.Username, vector.SyntheticPassword, Hex<32>(vector.Salt));
            Check(verifier == Hex<256>(vector.Verifier), "v2 verifier differs");
            auto privateB = Hex<256>(vector.PrivateB);
            auto publicA = Hex<256>(vector.PublicA);
            auto proof = Hex<32>(vector.ClientProof);
            auto challenge = Challenge::ForFixture(verifier, privateB);
            Check(challenge->PublicB() == Hex<256>(vector.PublicB), "public B differs");
            auto serverProof = challenge->Verify(publicA, proof);
            Check(serverProof && *serverProof == Hex<32>(vector.ServerProof), "server proof differs");
            Check(!challenge->Verify(publicA, proof), "challenge replay accepted");
            challenge = Challenge::ForFixture(verifier, privateB);
            proof[0] ^= 1;
            Check(!challenge->Verify(publicA, proof), "wrong proof accepted");
            Check(!challenge->Verify(publicA, Hex<32>(vector.ClientProof)), "failed challenge replay accepted");
            challenge = Challenge::ForFixture(verifier, privateB);
            Check(!challenge->Verify(Value{}, Hex<32>(vector.ClientProof)), "zero public A accepted");
            challenge = Challenge::ForFixture(verifier, privateB);
            Value over{};
            over.fill(0xFF);
            Check(!challenge->Verify(over, Hex<32>(vector.ClientProof)), "out-of-range public A accepted");
        }
        bool invalidVerifier = false;
        try
        {
            Challenge invalid(Value{});
        }
        catch (std::invalid_argument const&)
        {
            invalidVerifier = true;
        }
        Check(invalidVerifier, "zero stored verifier accepted");
        auto first = Register(Srp2Vectors[0].Username, Srp2Vectors[0].SyntheticPassword);
        auto second = Register(Srp2Vectors[0].Username, Srp2Vectors[0].SyntheticPassword);
        Check(first.PasswordSalt != second.PasswordSalt && first.PasswordVerifier != second.PasswordVerifier,
            "registration salt not fresh");
        Challenge one(first.PasswordVerifier), two(first.PasswordVerifier);
        Check(one.PublicB() != two.PublicB(), "ephemeral public B reused");
        std::cout << "SRP2: two independent fixtures, wrong proof, invalid A, replay and fresh randomness passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
