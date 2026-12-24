/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldCipher.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <algorithm>
#include <limits>
#include <memory>

namespace Forever::World
{
namespace
{
using Context = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
}

RecordCipher::RecordCipher(Key const& key, Direction direction, Mode mode, std::uint64_t firstCounter) noexcept
    : _key(key), _direction(direction), _mode(mode), _counter(firstCounter)
{
}

RecordCipher::~RecordCipher()
{
    OPENSSL_cleanse(_key.data(), _key.size());
}

std::array<std::uint8_t, 12> RecordCipher::Nonce() const noexcept
{
    std::array<std::uint8_t, 12> nonce{};
    for (std::size_t i = 0; i < 8; ++i)
        nonce[i] = std::uint8_t(_counter >> (8 * i));
    auto magic = _direction == Direction::ClientToServer ? "CLNT" : "SRVR";
    for (std::size_t i = 0; i < 4; ++i)
        nonce[8 + i] = std::uint8_t(magic[i]);
    return nonce;
}

std::optional<RecordCipher::Bytes> RecordCipher::Fail() noexcept
{
    _failed = true;
    OPENSSL_cleanse(_key.data(), _key.size());
    return std::nullopt;
}

std::optional<RecordCipher::Bytes> RecordCipher::Seal(std::span<std::uint8_t const> plaintext)
{
    if (_failed || _mode != Mode::Seal || _counter == std::numeric_limits<std::uint64_t>::max() ||
        plaintext.size() < OpcodeBytes || plaintext.size() >= NormalPayloadLimit)
        return Fail();

    Context ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    auto nonce = Nonce();
    Bytes record(HeaderBytes + plaintext.size());
    for (std::size_t i = 0; i < 4; ++i)
        record[i] = std::uint8_t(plaintext.size() >> (8 * i));

    std::array<std::uint8_t, EVP_MAX_BLOCK_LENGTH> finalBuffer{};
    int written = 0, final = 0;
    if (!ctx || EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, _key.data(), nonce.data()) != 1 ||
        EVP_EncryptUpdate(ctx.get(), record.data() + HeaderBytes, &written, plaintext.data(),
            static_cast<int>(plaintext.size())) != 1 || written != static_cast<int>(plaintext.size()) ||
        EVP_EncryptFinal_ex(ctx.get(), finalBuffer.data(), &final) != 1 || final != 0 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, TagBytes, record.data() + 4) != 1)
        return Fail();

    ++_counter;
    return record;
}

std::optional<RecordCipher::Bytes> RecordCipher::Open(std::span<std::uint8_t const> record)
{
    if (_failed || _mode != Mode::Open || _counter == std::numeric_limits<std::uint64_t>::max())
        return Fail();

    auto frame = DecodeFrame(record, Protection::Encrypted);
    if (frame.Status != DecodeStatus::Complete || frame.Consumed != record.size())
        return Fail();

    Context ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    auto nonce = Nonce();
    Bytes plaintext(frame.Payload.size());
    std::array<std::uint8_t, TagBytes> tag{};
    std::copy(frame.Tag.begin(), frame.Tag.end(), tag.begin());
    std::array<std::uint8_t, EVP_MAX_BLOCK_LENGTH> finalBuffer{};
    int written = 0, final = 0;
    if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, _key.data(), nonce.data()) != 1 ||
        EVP_DecryptUpdate(ctx.get(), plaintext.data(), &written, frame.Payload.data(),
            static_cast<int>(frame.Payload.size())) != 1 || written != static_cast<int>(plaintext.size()) ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, TagBytes, tag.data()) != 1 ||
        EVP_DecryptFinal_ex(ctx.get(), finalBuffer.data(), &final) != 1 || final != 0)
    {
        OPENSSL_cleanse(plaintext.data(), plaintext.size());
        return Fail();
    }

    ++_counter;
    return plaintext;
}
}
