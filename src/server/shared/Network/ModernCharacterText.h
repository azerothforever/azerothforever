/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_CHARACTER_TEXT_H
#define AZEROTHFOREVER_MODERN_CHARACTER_TEXT_H

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Forever::World
{
// Byte-level UTF8 validity only; no name availability, locale or gameplay authorization.
inline bool ValidCharacterText(std::string_view text, bool allowEmpty = false) noexcept
{
    if ((!allowEmpty && text.empty()) || text.size() > 63)
        return false;

    for (std::size_t i = 0; i < text.size();)
    {
        auto first = static_cast<std::uint8_t>(text[i++]);
        if (!first)
            return false;

        if (first < 0x80)
            continue;

        unsigned count = 0;
        std::uint32_t code = 0, minimum = 0;
        if (first >= 0xC2 && first <= 0xDF)
        {
            count = 1;
            code = first & 0x1F;
            minimum = 0x80;
        }
        else if (first >= 0xE0 && first <= 0xEF)
        {
            count = 2;
            code = first & 0x0F;
            minimum = 0x800;
        }
        else if (first >= 0xF0 && first <= 0xF4)
        {
            count = 3;
            code = first & 7;
            minimum = 0x10000;
        }
        else
            return false;

        if (count > text.size() - i)
            return false;

        for (unsigned j = 0; j < count; ++j)
        {
            auto next = static_cast<std::uint8_t>(text[i++]);
            if ((next & 0xC0) != 0x80)
                return false;

            code = (code << 6) | (next & 0x3F);
        }
        if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
            return false;
    }
    return true;
}
}

#endif
