/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_SRP2_H
#define AZEROTHFOREVER_BNET_SRP2_H

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace Forever::Bnet::Srp2
{
using Salt = std::array<std::uint8_t, 32>;
using Value = std::array<std::uint8_t, 256>;
using Proof = std::array<std::uint8_t, 32>;
inline constexpr unsigned Version = 2;
inline constexpr unsigned Iterations = 15000;

struct Registration
{
    Salt PasswordSalt;
    Value PasswordVerifier; // fixed-width big-endian, internal storage representation
};

std::string_view ModulusHex() noexcept;
std::string UsernameDigest(std::string_view normalizedLocalLogin);
Value DeriveVerifier(std::string_view srpUsername, std::string_view password, Salt const& salt);
Registration Register(std::string_view srpUsername, std::string_view password);

// One-use password proof. Salt, local account association, lifetime and rate limits belong to the login service.
class Challenge
{
public:
    explicit Challenge(Value const& verifier);
    ~Challenge();
    Challenge(Challenge const&) = delete;
    Challenge& operator=(Challenge const&) = delete;

    Value const& PublicB() const noexcept { return _publicB; }
    std::optional<Proof> Verify(Value const& publicA, Proof const& clientProof);

#ifdef FOREVER_SRP2_TESTING
    // Compiled only by the independent regression target; never available in production.
    static std::unique_ptr<Challenge> ForFixture(Value const& verifier, Value const& privateB);
#endif

private:
#ifdef FOREVER_SRP2_TESTING
    Challenge(Value const& verifier, Value const& privateB);
#endif
    Value _verifier;
    Value _privateB;
    Value _publicB;
    bool _used = false;
};
}

#endif
