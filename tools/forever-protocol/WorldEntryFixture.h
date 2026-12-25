/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_WORLD_ENTRY_FIXTURE_H
#define AZEROTHFOREVER_WORLD_ENTRY_FIXTURE_H

#include "ModernWorldEntryCandidate.h"
#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace Forever::World::Test
{
template<class T>
T Parse(std::string_view text)
{
    T value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        throw std::runtime_error("invalid point argument");

    return value;
}

inline bool Hole(std::string_view text)
{
    if (text != "0" && text != "1")
        throw std::runtime_error("invalid boolean argument");

    return text == "1";
}

inline ModernCharacterLocation ParseLocation(char** argv, WorldIdentity const& identity, ModernGuid const& guid)
{
    return {identity, guid, Parse<std::int32_t>(argv[2]),
        {Parse<float>(argv[3]), Parse<float>(argv[4]), Parse<float>(argv[5]), Parse<float>(argv[6])}, 7};
}

inline WorldEntryTerrainEvidence ParseTerrain(char** argv, ModernCharacterLocation const& point)
{
    return {71619, point.Map, Parse<std::uint16_t>(argv[7]), Parse<std::uint16_t>(argv[8]),
        Parse<std::uint32_t>(argv[9]), Parse<std::uint32_t>(argv[10]), point.Position.X, point.Position.Y,
        {Parse<float>(argv[11]), Parse<std::uint32_t>(argv[12]), Hole(argv[13])},
        {Parse<float>(argv[14]), Parse<std::uint32_t>(argv[15]), Hole(argv[16])}};
}

inline WorldEntryLocalGeometry ParseLocal(int argc, char** argv, ModernCharacterLocation const& point)
{
    if (argc != 24 && argc != 34)
        throw std::runtime_error("wrong local argument count");

    WorldEntryLocalGeometry geometry{point, ParseTerrain(argv, point), Hole(argv[17]), Hole(argv[18]), {}, {},
        WorldEntryGroundProjection{Parse<float>(argv[19]), Parse<float>(argv[20]), Parse<float>(argv[21]),
            Parse<float>(argv[22]), Hole(argv[23])}};
    auto wmo = [&](int offset)
    {
        return WorldEntryWmoSupport{Parse<std::uint32_t>(argv[offset]), Parse<std::uint32_t>(argv[offset + 1]),
            Parse<std::uint32_t>(argv[offset + 2]), Parse<float>(argv[offset + 3]), Parse<float>(argv[offset + 4])};
    };
    if (argc == 34)
    {
        geometry.SourceWmo = wmo(24);
        geometry.NativeWmo = wmo(29);
    }

    return geometry;
}
}
#endif
