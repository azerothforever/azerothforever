/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cstdint>
#include <optional>
#include <span>

struct WdtTile
{
    std::uint32_t Version;
    std::uint32_t Flags;
    std::uint32_t PresentTiles;
    std::uint32_t TilesWithRootId;
    std::uint32_t RootAdt;
    std::uint32_t Obj0Adt;
    std::uint32_t Obj1Adt;
    std::uint32_t Tex0Adt;
};

struct TerrainSamplePoint
{
    float Row;
    float Column;
};

struct TerrainSample
{
    float Height;
    std::uint32_t AreaId;
    bool Hole;
};

struct AdtTerrain
{
    std::uint32_t Version;
    std::uint32_t Cells;
    std::uint32_t HeightSamples;
    float MinHeight;
    float MaxHeight;
    std::optional<TerrainSample> Sample;
};

WdtTile ReadWdtTile(std::span<std::uint8_t const> data, std::uint32_t x, std::uint32_t y);
AdtTerrain ReadAdtTerrain(std::span<std::uint8_t const> data,
    std::optional<TerrainSamplePoint> point = std::nullopt);
