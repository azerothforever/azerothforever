/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Terrain.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace
{
using Bytes = std::span<std::uint8_t const>;

void Require(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

std::uint32_t U32(Bytes data, std::size_t offset)
{
    Require(offset <= data.size() && data.size() - offset >= 4, "truncated terrain integer");
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
        value |= std::uint32_t(data[offset + i]) << (8 * i);

    return value;
}

float F32(Bytes data, std::size_t offset)
{
    float value = std::bit_cast<float>(U32(data, offset));
    Require(std::isfinite(value), "nonfinite terrain height");
    return value;
}

struct Chunk
{
    std::array<char, 4> Name;
    Bytes Data;

    bool Is(std::string_view name) const
    {
        return name.size() == Name.size() && std::equal(Name.begin(), Name.end(), name.begin());
    }
};

Chunk NextChunk(Bytes data, std::size_t& offset)
{
    Require(offset <= data.size() && data.size() - offset >= 8, "truncated terrain chunk header");
    std::uint32_t size = U32(data, offset + 4);
    Require(size <= data.size() - offset - 8, "terrain chunk outside file");
    Chunk chunk{ { char(data[offset + 3]), char(data[offset + 2]), char(data[offset + 1]),
        char(data[offset]) }, data.subspan(offset + 8, size) };
    offset += 8 + size;
    return chunk;
}

void SetOnce(Bytes& destination, Bytes chunk)
{
    Require(destination.empty(), "duplicate terrain chunk");
    Require(!chunk.empty(), "empty mandatory terrain chunk");
    destination = chunk;
}

std::uint32_t Version(Bytes data, std::size_t& offset)
{
    Chunk version = NextChunk(data, offset);
    Require(version.Is("MVER") && version.Data.size() == 4, "missing terrain version");
    std::uint32_t value = U32(version.Data, 0);
    Require(value == 18, "unsupported terrain version");
    return value;
}
}

WdtTile ReadWdtTile(Bytes data, std::uint32_t x, std::uint32_t y)
{
    constexpr std::size_t Grid = 64;
    Require(x < Grid && y < Grid, "tile coordinates outside WDT");
    std::size_t offset = 0;
    WdtTile result{};
    result.Version = Version(data, offset);
    Bytes mphd;
    Bytes main;
    Bytes maid;
    while (offset < data.size())
    {
        Chunk chunk = NextChunk(data, offset);
        if (chunk.Is("MPHD"))
            SetOnce(mphd, chunk.Data);
        else if (chunk.Is("MAIN"))
            SetOnce(main, chunk.Data);
        else if (chunk.Is("MAID"))
            SetOnce(maid, chunk.Data);
    }

    Require(mphd.size() >= 32 && main.size() == Grid * Grid * 8, "missing or invalid WDT MPHD/MAIN");
    result.Flags = U32(mphd, 0);
    Require((result.Flags & 0x200) && maid.size() == Grid * Grid * 32, "WDT FileDataID MAID absent or invalid");
    for (std::size_t tile = 0; tile < Grid * Grid; ++tile)
    {
        if ((U32(main, tile * 8) & 1) == 0)
            continue;

        ++result.PresentTiles;
        if (U32(maid, tile * 32))
            ++result.TilesWithRootId;
    }

    std::size_t tile = std::size_t(y) * Grid + x;
    Require((U32(main, tile * 8) & 1) != 0, "selected WDT tile is absent");
    result.RootAdt = U32(maid, tile * 32);
    result.Obj0Adt = U32(maid, tile * 32 + 4);
    result.Obj1Adt = U32(maid, tile * 32 + 8);
    result.Tex0Adt = U32(maid, tile * 32 + 12);
    Require(result.RootAdt != 0, "selected WDT tile lacks a root ADT FileDataID");
    return result;
}

AdtTerrain ReadAdtTerrain(Bytes data, std::optional<TerrainSamplePoint> point)
{
    constexpr std::size_t CellHeaderSize = 128;
    constexpr std::uint32_t CellsPerTile = 256;
    constexpr std::uint32_t SamplesPerCell = 145;
    std::size_t offset = 0;
    AdtTerrain result{};
    result.Version = Version(data, offset);
    result.MinHeight = std::numeric_limits<float>::infinity();
    result.MaxHeight = -std::numeric_limits<float>::infinity();
    std::array<bool, CellsPerTile> seen{};
    if (point)
        Require(std::isfinite(point->Row) && std::isfinite(point->Column) &&
            point->Row >= 0 && point->Row < 128 && point->Column >= 0 && point->Column < 128,
            "sample outside the selected ADT tile");

    while (offset < data.size())
    {
        Chunk chunk = NextChunk(data, offset);
        if (!chunk.Is("MCNK"))
            continue;

        Require(chunk.Data.size() >= CellHeaderSize, "truncated ADT MCNK");
        std::uint32_t x = U32(chunk.Data, 4);
        std::uint32_t y = U32(chunk.Data, 8);
        Require(x < 16 && y < 16 && !seen[y * 16 + x], "invalid or duplicate ADT cell coordinate");
        seen[y * 16 + x] = true;
        // MCNK position stores horizontal coordinates before the actual terrain height.
        float base = F32(chunk.Data, 112);
        std::size_t subOffset = CellHeaderSize;
        Bytes heights;
        while (subOffset < chunk.Data.size())
        {
            Chunk sub = NextChunk(chunk.Data, subOffset);
            if (sub.Is("MCVT"))
            {
                heights = sub.Data;
                break; // Only MCVT is required for this terrain-height probe.
            }
        }

        Require(heights.size() == SamplesPerCell * 4, "missing or invalid ADT MCVT height data");
        for (std::size_t i = 0; i < heights.size(); i += 4)
        {
            float height = base + F32(heights, i);
            Require(std::isfinite(height), "nonfinite absolute ADT height");
            result.MinHeight = std::min(result.MinHeight, height);
            result.MaxHeight = std::max(result.MaxHeight, height);
        }

        if (point && static_cast<std::uint32_t>(point->Row) / 8 == y &&
            static_cast<std::uint32_t>(point->Column) / 8 == x)
        {
            float row = point->Row - 8 * y;
            float column = point->Column - 8 * x;
            auto r = static_cast<std::size_t>(row);
            auto c = static_cast<std::size_t>(column);
            row -= static_cast<float>(r);
            column -= static_cast<float>(c);
            auto heightAt = [&](std::size_t entry) { return base + F32(heights, entry * 4); };
            float h00 = heightAt(r * 17 + c);
            float h10 = heightAt((r + 1) * 17 + c);
            float h01 = heightAt(r * 17 + c + 1);
            float h11 = heightAt((r + 1) * 17 + c + 1);
            float center = heightAt(r * 17 + c + 9);
            float height = 0;
            // Interpolate the matching triangle of the four-corner / center terrain mesh.
            if (row + column < 1)
            {
                if (row > column)
                    height = h00 * (1 - row - column) + h10 * (row - column) + center * (2 * column);
                else
                    height = h00 * (1 - row - column) + h01 * (column - row) + center * (2 * row);
            }
            else if (row > column)
                height = h11 * (row + column - 1) + h10 * (row - column) + center * (2 * (1 - row));
            else
                height = h11 * (row + column - 1) + h01 * (column - row) + center * (2 * (1 - column));

            bool hole = false;
            if (U32(chunk.Data, 0) & 0x10000)
                hole = (chunk.Data[20 + r] & (1U << c)) != 0;
            else
                hole = (U32(chunk.Data, 60) & (1U << ((r / 2) * 4 + c / 2))) != 0;

            result.Sample = TerrainSample{ height, U32(chunk.Data, 52), hole };
        }

        ++result.Cells;
        result.HeightSamples += SamplesPerCell;
    }

    Require(result.Cells == CellsPerTile, "ADT root does not contain all 256 terrain cells");
    Require(!point || result.Sample.has_value(), "requested terrain sample is unavailable");
    return result;
}
