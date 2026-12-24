/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Srp2.h"
#include <openssl/bn.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <vector>

namespace Forever::Bnet::Srp2
{
namespace
{
using Bytes = std::span<std::uint8_t const>;
using Bn = std::unique_ptr<BIGNUM, decltype(&BN_clear_free)>;
using Context = std::unique_ptr<BN_CTX, decltype(&BN_CTX_free)>;

// Public 2048-bit v2 group from the referenced SRP6 implementation (RFC 5054 group).
constexpr char GroupModulusHex[] =
    "AC6BDB41324A9A9BF166DE5E1389582FAF72B6651987EE07FC3192943DB56050A37329CBB4A099ED8193E0757767A13DD5"
    "2312AB4B03310DCD7F48A9DA04FD50E8083969EDB767B0CF6095179A163AB3661A05FBD5FAAAE82918A9962F0B93B855"
    "F97993EC975EEAA80D740ADBF4FF747359D041D5C33EA71D281E446B14773BCA97B43A23FB801676BD207A436C6481F1"
    "D2B9078717461A5B9D32E688F87748544523B524B0D57D5EA77A2775D2ECFA032CFBDBF52FB3786160279004E57AE6A"
    "F874E7303CE53299CCC041C7BC308D82A5698F3A8D0C38271AE35F8E9DBFBB694B5C803D89F7AE435DE236D525F54759"
    "B65E372FCD68EF20FA7111F9E4AFF73";

struct Cleanse
{
    void* Data;
    std::size_t Size;
    ~Cleanse() { OPENSSL_cleanse(Data, Size); }
};

void Require(bool result)
{
    if (!result)
        throw std::runtime_error("SRP2 cryptographic operation failed");
}

Bn Number()
{
    Bn value(BN_secure_new(), BN_clear_free);
    Require(bool(value));
    return value;
}

Context MakeContext()
{
    Context context(BN_CTX_secure_new(), BN_CTX_free);
    Require(bool(context));
    return context;
}

Bn Modulus()
{
    BIGNUM* raw = nullptr;
    int parsed = BN_hex2bn(&raw, GroupModulusHex);
    Bn value(raw, BN_clear_free);
    Require(parsed == 512 && BN_num_bits(value.get()) == 2048);
    return value;
}

Bn FromBytes(Bytes bytes)
{
    auto value = Number();
    Require(BN_bin2bn(bytes.data(), static_cast<int>(bytes.size()), value.get()) != nullptr);
    return value;
}

Value Fixed(BIGNUM const* value)
{
    Value bytes{};
    Require(BN_bn2binpad(value, bytes.data(), static_cast<int>(bytes.size())) == static_cast<int>(bytes.size()));
    return bytes;
}

std::vector<std::uint8_t> Evidence(BIGNUM const* value)
{
    // Reference's positive signed big-endian representation; leading zero is significant.
    std::vector<std::uint8_t> bytes((BN_num_bits(value) + 8) / 8);
    Require(BN_bn2binpad(value, bytes.data(), static_cast<int>(bytes.size())) == static_cast<int>(bytes.size()));
    return bytes;
}

Proof Hash(std::initializer_list<Bytes> parts)
{
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    Require(bool(context) && EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) == 1);
    for (auto bytes : parts)
        Require(EVP_DigestUpdate(context.get(), bytes.data(), bytes.size()) == 1);
    Proof digest{};
    unsigned size = 0;
    Require(EVP_DigestFinal_ex(context.get(), digest.data(), &size) == 1 && size == digest.size());
    return digest;
}

Bn Power(BIGNUM const* base, BIGNUM const* exponent, BIGNUM const* modulus, BN_CTX* context)
{
    auto result = Number();
    Require(BN_mod_exp_mont_consttime(result.get(), base, exponent, modulus, context, nullptr) == 1);
    return result;
}

Bn Generator()
{
    auto value = Number();
    Require(BN_set_word(value.get(), 2) == 1);
    return value;
}

bool InRange(BIGNUM const* value, BIGNUM const* modulus)
{
    return !BN_is_negative(value) && !BN_is_zero(value) && BN_cmp(value, modulus) < 0;
}

Bn Multiplier(BIGNUM const* modulus, BIGNUM const* generator)
{
    return FromBytes(Hash({ Fixed(modulus), Fixed(generator) }));
}

Value RandomExponent()
{
    auto modulus = Modulus();
    Require(BN_sub_word(modulus.get(), 1) == 1);
    auto exponent = Number();
    Require(BN_priv_rand_range(exponent.get(), modulus.get()) == 1);
    Require(BN_add_word(exponent.get(), 1) == 1);
    return Fixed(exponent.get());
}

Value CalculatePublicB(Value const& verifier, Value const& privateB)
{
    auto modulus = Modulus();
    auto v = FromBytes(verifier);
    auto b = FromBytes(privateB);
    if (!InRange(v.get(), modulus.get()) || BN_is_one(v.get()) || !InRange(b.get(), modulus.get()))
        throw std::invalid_argument("Invalid SRP2 verifier or private exponent");
    auto context = MakeContext();
    auto g = Generator();
    auto k = Multiplier(modulus.get(), g.get());
    auto publicB = Power(g.get(), b.get(), modulus.get(), context.get());
    auto kv = Number();
    Require(BN_mod_mul(kv.get(), k.get(), v.get(), modulus.get(), context.get()) == 1);
    Require(BN_mod_add(publicB.get(), publicB.get(), kv.get(), modulus.get(), context.get()) == 1);
    Require(!BN_is_zero(publicB.get()));
    return Fixed(publicB.get());
}
}

std::string_view ModulusHex() noexcept
{
    return GroupModulusHex;
}

std::string UsernameDigest(std::string_view normalizedLocalLogin)
{
    if (normalizedLocalLogin.empty() || normalizedLocalLogin.size() > 254)
        throw std::invalid_argument("Invalid local account identifier length");
    auto digest = Hash({ Bytes(reinterpret_cast<std::uint8_t const*>(normalizedLocalLogin.data()), normalizedLocalLogin.size()) });
    constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    result.reserve(64);
    for (auto byte : digest)
    {
        result += hex[byte >> 4];
        result += hex[byte & 0xF];
    }
    return result;
}

Value DeriveVerifier(std::string_view srpUsername, std::string_view password, Salt const& salt)
{
    if (srpUsername.size() != 64 || srpUsername.find_first_not_of("0123456789ABCDEF") != std::string_view::npos ||
        password.empty() || password.size() > 1024)
        throw std::invalid_argument("Invalid SRP2 registration input");
    std::string input(srpUsername);
    input += ':';
    input += password;
    Cleanse inputGuard{ input.data(), input.size() };
    std::array<std::uint8_t, 64> raw{};
    Cleanse rawGuard{ raw.data(), raw.size() };
    Require(PKCS5_PBKDF2_HMAC(input.data(), static_cast<int>(input.size()), salt.data(), static_cast<int>(salt.size()),
        Iterations, EVP_sha512(), static_cast<int>(raw.size()), raw.data()) == 1);
    auto x = FromBytes(raw);
    if (raw[0] & 0x80)
    {
        auto adjustment = Number();
        Require(BN_set_bit(adjustment.get(), 512) == 1 && BN_sub(x.get(), x.get(), adjustment.get()) == 1);
    }
    auto modulus = Modulus();
    auto order = Number();
    auto context = MakeContext();
    Require(BN_copy(order.get(), modulus.get()) != nullptr && BN_sub_word(order.get(), 1) == 1);
    Require(BN_nnmod(x.get(), x.get(), order.get(), context.get()) == 1 && !BN_is_zero(x.get()));
    auto g = Generator();
    auto verifier = Power(g.get(), x.get(), modulus.get(), context.get());
    Require(!BN_is_one(verifier.get()));
    return Fixed(verifier.get());
}

Registration Register(std::string_view srpUsername, std::string_view password)
{
    Registration result{};
    Require(RAND_bytes(result.PasswordSalt.data(), static_cast<int>(result.PasswordSalt.size())) == 1);
    result.PasswordVerifier = DeriveVerifier(srpUsername, password, result.PasswordSalt);
    return result;
}

Challenge::Challenge(Value const& verifier)
    : _verifier(verifier), _privateB(RandomExponent())
{
    try
    {
        _publicB = CalculatePublicB(_verifier, _privateB);
    }
    catch (...)
    {
        OPENSSL_cleanse(_privateB.data(), _privateB.size());
        OPENSSL_cleanse(_verifier.data(), _verifier.size());
        throw;
    }
}

#ifdef FOREVER_SRP2_TESTING
Challenge::Challenge(Value const& verifier, Value const& privateB)
    : _verifier(verifier), _privateB(privateB), _publicB(CalculatePublicB(_verifier, _privateB))
{
}

std::unique_ptr<Challenge> Challenge::ForFixture(Value const& verifier, Value const& privateB)
{
    return std::unique_ptr<Challenge>(new Challenge(verifier, privateB));
}
#endif

Challenge::~Challenge()
{
    OPENSSL_cleanse(_privateB.data(), _privateB.size());
    OPENSSL_cleanse(_verifier.data(), _verifier.size());
}

std::optional<Proof> Challenge::Verify(Value const& publicA, Proof const& clientProof)
{
    if (_used)
        return {};
    _used = true;
    Cleanse privateGuard{ _privateB.data(), _privateB.size() };
    Cleanse verifierGuard{ _verifier.data(), _verifier.size() };
    auto modulus = Modulus();
    auto a = FromBytes(publicA);
    if (!InRange(a.get(), modulus.get()) || BN_is_one(a.get()))
        return {};
    auto B = FromBytes(_publicB);
    auto u = FromBytes(Hash({ publicA, _publicB }));
    if (BN_is_zero(u.get()))
        return {};
    auto context = MakeContext();
    auto v = FromBytes(_verifier);
    auto b = FromBytes(_privateB);
    auto base = Power(v.get(), u.get(), modulus.get(), context.get());
    Require(BN_mod_mul(base.get(), base.get(), a.get(), modulus.get(), context.get()) == 1);
    auto shared = Power(base.get(), b.get(), modulus.get(), context.get());
    if (BN_is_zero(shared.get()) || BN_is_one(shared.get()))
        return {};
    auto aBytes = Evidence(a.get());
    auto bBytes = Evidence(B.get());
    auto sharedBytes = Evidence(shared.get());
    Cleanse sharedGuard{ sharedBytes.data(), sharedBytes.size() };
    auto expected = Hash({ aBytes, bBytes, sharedBytes });
    if (CRYPTO_memcmp(expected.data(), clientProof.data(), expected.size()) != 0)
        return {};
    auto m1 = FromBytes(clientProof);
    return Hash({ aBytes, Evidence(m1.get()), sharedBytes });
}
}
