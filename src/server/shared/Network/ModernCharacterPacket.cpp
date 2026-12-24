/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Candidate wire layouts reference TrinityCore / Karrz1/ForeverCore@719197e.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernCharacterPacket.h"
#include "ModernCharacterText.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace Forever::World
{
namespace
{
class Reader
{
public:
    explicit Reader(std::span<std::uint8_t const> bytes) : _bytes(bytes) { }

    std::uint32_t Bits(unsigned count)
    {
        std::uint32_t result = 0;
        for (unsigned i = 0; i < count; ++i)
        {
            if (!_valid || _offset == _bytes.size())
            {
                _valid = false;
                return 0;
            }
            result = (result << 1) | ((_bytes[_offset] >> (7 - _bit)) & 1);
            if (++_bit == 8)
            {
                _bit = 0;
                ++_offset;
            }
        }
        return result;
    }

    void Align()
    {
        if (_bit && Bits(8 - _bit))
            _valid = false;
    }

    std::span<std::uint8_t const> Take(std::size_t count)
    {
        if (!_valid || _bit || count > _bytes.size() - _offset)
        {
            _valid = false;
            return {};
        }
        auto result = _bytes.subspan(_offset, count);
        _offset += count;
        return result;
    }

    std::uint32_t UInt(std::size_t width)
    {
        auto data = Take(width);
        std::uint32_t result = 0;
        for (std::size_t i = 0; i < data.size(); ++i)
            result |= std::uint32_t(data[i]) << (8 * i);

        return result;
    }

    std::int32_t Int() { return std::bit_cast<std::int32_t>(UInt(4)); }

    std::string_view Text(std::size_t length)
    {
        auto data = Take(length);
        auto text = data.empty() ? std::string_view{} :
            std::string_view(reinterpret_cast<char const*>(data.data()), data.size());
        if (!ValidCharacterText(text, true))
            _valid = false;

        return text;
    }

    bool Valid() const { return _valid; }
    bool Done() const { return _valid && !_bit && _offset == _bytes.size(); }

private:
    std::span<std::uint8_t const> _bytes;
    std::size_t _offset = 0;
    unsigned _bit = 0;
    bool _valid = true;
};
}

std::optional<PackedGuid> DecodePackedGuid(std::span<std::uint8_t const> bytes) noexcept
{
    if (bytes.size() < 2)
        return {};

    auto mask = static_cast<std::uint16_t>(bytes[0] | (std::uint16_t(bytes[1]) << 8));
    auto count = static_cast<std::size_t>(std::popcount(mask));
    if (bytes.size() - 2 < count || (mask && !(mask & 0x8000)))
        return {};

    PackedGuid result{{}, 2 + count};
    std::size_t offset = 2;
    for (std::size_t i = 0; i < result.Value.size(); ++i)
    {
        if (!(mask & (1u << i)))
            continue;

        if (!bytes[offset])
            return {};

        result.Value[i] = bytes[offset++];
    }
    return result;
}

std::optional<std::vector<std::uint8_t>> EncodePackedGuid(ModernGuid const& guid)
{
    if (!guid.back() && std::any_of(guid.begin(), guid.end(), [](auto byte) { return byte != 0; }))
        return {};

    std::vector<std::uint8_t> bytes(2);
    bytes.reserve(18);
    for (std::size_t i = 0; i < guid.size(); ++i)
    {
        if (!guid[i])
            continue;

        bytes[i / 8] |= static_cast<std::uint8_t>(1u << (i % 8));
        bytes.push_back(guid[i]);
    }
    return bytes;
}

bool DecodeCharacterListRequest(std::span<std::uint8_t const> payload) noexcept
{
    return payload.empty();
}

std::array<std::uint8_t, 30> EncodeCharacterListUnavailable() noexcept
{
    // All flags, counts and maximum level zero; never report a successful roster fetch.
    return {};
}

std::optional<CharacterCreateRequest> DecodeCharacterCreate(std::span<std::uint8_t const> payload)
{
    Reader in(payload);
    CharacterCreateRequest result;
    auto nameSize = in.Bits(6);
    bool hasTemplate = in.Bits(1) != 0;
    result.TrialBoost = in.Bits(1) != 0;
    result.UseNpe = in.Bits(1) != 0;
    result.HardcoreSelfFound = in.Bits(1) != 0;
    result.UnknownFlags = static_cast<std::uint8_t>(in.Bits(2));
    auto surnameSize = in.Bits(6);
    in.Align();
    result.Race = static_cast<std::uint8_t>(in.UInt(1));
    result.Class = static_cast<std::uint8_t>(in.UInt(1));
    result.Sex = static_cast<std::uint8_t>(in.UInt(1));
    auto count = in.UInt(4);
    result.Unknown = in.Int();
    result.Season = in.Int();
    if (!in.Valid() || !nameSize || count > MaxCustomizations)
        return {};

    result.Name = in.Text(nameSize);
    result.Surname = in.Text(surnameSize);
    if (hasTemplate)
        result.Template = in.Int();

    if (!in.Valid())
        return {};

    result.Customizations.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        CustomizationChoice choice{in.UInt(4), in.UInt(4)};
        if (!in.Valid() || std::any_of(result.Customizations.begin(), result.Customizations.end(),
            [&](auto const& item) { return item.Option == choice.Option; }))
            return {};

        result.Customizations.push_back(choice);
    }
    if (!in.Done())
        return {};

    return result;
}

std::optional<PlayerLoginRequest> DecodePlayerLogin(std::span<std::uint8_t const> payload) noexcept
{
    auto guid = DecodePackedGuid(payload);
    if (!guid || !guid->Value.back())
        return {};

    Reader in(payload.subspan(guid->Consumed));
    float farClip = std::bit_cast<float>(in.UInt(4));
    bool rpe = in.Bits(1) != 0;
    in.Align();
    if (!in.Done() || !std::isfinite(farClip) || farClip < 0)
        return {};

    return PlayerLoginRequest{guid->Value, farClip, rpe};
}
}
