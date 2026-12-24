/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_TEST_SRP2_CLIENT_H
#define AZEROTHFOREVER_TEST_SRP2_CLIENT_H

#include "LocalLoginService.h"
#include <boost/multiprecision/cpp_int.hpp>
#include <openssl/evp.h>
#include <array>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <vector>

// Test-only client calculation with Boost multiprecision, not the production OpenSSL BIGNUM path.
namespace TestSrp2
{
using namespace Forever::Bnet;
using Int = boost::multiprecision::cpp_int;
using Bytes = std::span<std::uint8_t const>;

inline Int Read(Bytes bytes)
{
    Int result = 0;
    for (auto byte : bytes)
    {
        result <<= 8;
        result |= byte;
    }
    return result;
}

inline void Write(Int value, std::span<std::uint8_t> bytes)
{
    for (auto it = bytes.rbegin(); it != bytes.rend(); ++it)
    {
        *it = static_cast<std::uint8_t>(value & 0xFF);
        value >>= 8;
    }
    if (value != 0)
        throw std::runtime_error("Test SRP value overflow");
}

inline Srp2::Value Fixed(Int const& value)
{
    Srp2::Value bytes{};
    Write(value, bytes);
    return bytes;
}

inline std::vector<std::uint8_t> Evidence(Int const& value)
{
    unsigned bits = value == 0 ? 0 : boost::multiprecision::msb(value) + 1;
    std::vector<std::uint8_t> bytes((bits + 8) / 8);
    Write(value, bytes);
    return bytes;
}

inline Srp2::Proof Hash(std::initializer_list<Bytes> parts)
{
    std::vector<std::uint8_t> input;
    for (auto bytes : parts)
        input.insert(input.end(), bytes.begin(), bytes.end());
    Srp2::Proof result{};
    unsigned size = 0;
    if (EVP_Digest(input.data(), input.size(), result.data(), &size, EVP_sha256(), nullptr) != 1 ||
        size != result.size())
        throw std::runtime_error("Test SRP digest failed");
    return result;
}

struct ClientProof
{
    Srp2::Value PublicA;
    Srp2::Proof M1;
    Srp2::Proof M2;
};

inline ClientProof Prove(LoginChallengeReply const& challenge, std::string_view password)
{
    // RFC 5054 2048-bit group, matching the checked reference vectors; fixed test-only client exponent.
    Int n("0xAC6BDB41324A9A9BF166DE5E1389582FAF72B6651987EE07FC3192943DB56050A37329CBB4A099ED8193E0757767A13DD5"
        "2312AB4B03310DCD7F48A9DA04FD50E8083969EDB767B0CF6095179A163AB3661A05FBD5FAAAE82918A9962F0B93B855"
        "F97993EC975EEAA80D740ADBF4FF747359D041D5C33EA71D281E446B14773BCA97B43A23FB801676BD207A436C6481F1"
        "D2B9078717461A5B9D32E688F87748544523B524B0D57D5EA77A2775D2ECFA032CFBDBF52FB3786160279004E57AE6A"
        "F874E7303CE53299CCC041C7BC308D82A5698F3A8D0C38271AE35F8E9DBFBB694B5C803D89F7AE435DE236D525F54759"
        "B65E372FCD68EF20FA7111F9E4AFF73");
    Int privateA("0x112233445566778899AABBCCDDEEFF0123456789ABCDEF1122334455667788");
    Int g = 2;
    auto publicA = Fixed(boost::multiprecision::powm(g, privateA, n));
    std::string input = challenge.Username + ':' + std::string(password);
    std::array<std::uint8_t, 64> raw{};
    if (PKCS5_PBKDF2_HMAC(input.data(), static_cast<int>(input.size()), challenge.Salt.data(),
        static_cast<int>(challenge.Salt.size()), Srp2::Iterations, EVP_sha512(), static_cast<int>(raw.size()), raw.data()) != 1)
        throw std::runtime_error("Test SRP PBKDF failed");
    Int x = Read(raw);
    if (raw[0] & 0x80)
        x -= Int(1) << 512;
    Int order = n - 1;
    x %= order;
    if (x < 0)
        x += order;
    Int k = Read(Hash({ Fixed(n), Fixed(g) }));
    Int u = Read(Hash({ publicA, challenge.PublicB }));
    Int v = boost::multiprecision::powm(g, x, n);
    Int base = (Read(challenge.PublicB) - k * v) % n;
    if (base < 0)
        base += n;
    Int exponent = privateA + u * x;
    Int shared = boost::multiprecision::powm(base, exponent, n);
    auto aBytes = Evidence(Read(publicA));
    auto bBytes = Evidence(Read(challenge.PublicB));
    auto sharedBytes = Evidence(shared);
    auto m1 = Hash({ aBytes, bBytes, sharedBytes });
    auto m2 = Hash({ aBytes, Evidence(Read(m1)), sharedBytes });
    return { publicA, m1, m2 };
}
}

#endif
