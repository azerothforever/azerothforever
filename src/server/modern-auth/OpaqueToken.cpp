/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "OpaqueToken.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdexcept>

namespace Forever::Bnet::Detail
{
namespace
{
constexpr std::size_t RandomSize = 20;
constexpr char Hex[] = "0123456789ABCDEF";
}

std::string MakeToken(std::string_view prefix)
{
    std::string token(prefix);
    token.resize(prefix.size() + RandomSize * 2, '0');
    std::array<std::uint8_t, RandomSize> random{};
    if (RAND_bytes(random.data(), static_cast<int>(random.size())) != 1)
    {
        OPENSSL_cleanse(random.data(), random.size());
        throw std::runtime_error("Opaque token generation failed");
    }
    for (std::size_t i = 0; i < random.size(); ++i)
    {
        token[prefix.size() + 2 * i] = Hex[random[i] >> 4];
        token[prefix.size() + 2 * i + 1] = Hex[random[i] & 0x0F];
    }
    OPENSSL_cleanse(random.data(), random.size());
    return token;
}

std::optional<TokenDigest> DigestToken(std::string_view token, std::string_view prefix)
{
    if (token.size() != prefix.size() + RandomSize * 2 || !token.starts_with(prefix) ||
        token.substr(prefix.size()).find_first_not_of(Hex) != std::string_view::npos)
        return {};
    TokenDigest digest{};
    unsigned size = 0;
    if (EVP_Digest(token.data(), token.size(), digest.data(), &size, EVP_sha256(), nullptr) != 1 ||
        size != digest.size())
        throw std::runtime_error("Opaque token digest failed");
    return digest;
}
}
