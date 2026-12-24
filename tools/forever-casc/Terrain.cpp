/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Terrain.h"
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <istream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

#ifdef FOREVER_NATIVE_G3D
#include <G3D/Matrix3.h>
#include <G3D/Quat.h>
#include <G3D/g3dmath.h>
#endif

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

std::uint64_t U64(Bytes data, std::size_t offset)
{
    return U32(data, offset) | (std::uint64_t(U32(data, offset + 4)) << 32);
}

std::uint16_t U16(Bytes data, std::size_t offset)
{
    Require(offset <= data.size() && data.size() - offset >= 2, "truncated terrain short");
    return std::uint16_t(data[offset]) | std::uint16_t(data[offset + 1]) << 8;
}

float F32(Bytes data, std::size_t offset)
{
    float value = std::bit_cast<float>(U32(data, offset));
    Require(std::isfinite(value), "nonfinite terrain height");
    return value;
}

// Same four-triangle interpolation for source and modern terrain cells.
float InterpolateTerrain(float row, float column, float h00, float h10, float h01, float h11, float center)
{
    if (row + column < 1)
    {
        if (row > column)
            return h00 * (1 - row - column) + h10 * (row - column) + center * (2 * column);
        return h00 * (1 - row - column) + h01 * (column - row) + center * (2 * row);
    }
    if (row > column)
        return h11 * (row + column - 1) + h10 * (row - column) + center * (2 * (1 - row));
    return h11 * (row + column - 1) + h01 * (column - row) + center * (2 * (1 - column));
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

void InspectMh2o(Bytes data, AdtTerrain& terrain, std::span<LiquidFormatResolution const> resolutions,
    TerrainGrid* grid, std::vector<LiquidLayer>* layers)
{
    constexpr std::size_t HeaderBytes = 256 * 12;
    constexpr std::size_t LayerBytes = 24;
    Require(data.size() >= HeaderBytes, "truncated MH2O cell headers");
    terrain.MinLiquidLevel = std::numeric_limits<float>::infinity();
    terrain.MaxLiquidLevel = -std::numeric_limits<float>::infinity();
    terrain.MinLiquidVertex = std::numeric_limits<float>::infinity();
    terrain.MaxLiquidVertex = -std::numeric_limits<float>::infinity();
    for (std::size_t pos = 0; pos < HeaderBytes; pos += 12)
    {
        std::size_t instances = U32(data, pos);
        std::uint32_t count = U32(data, pos + 4);
        std::size_t attributes = U32(data, pos + 8);
        if (!count)
            continue;

        Require(count <= 64 && instances >= HeaderBytes && instances <= data.size() &&
            count <= (data.size() - instances) / LayerBytes, "MH2O layer count or instances outside bound");
        terrain.MaxLiquidLayersPerCell = std::max(terrain.MaxLiquidLayersPerCell, count);
        if (count > 1)
            ++terrain.MultiLiquidCells;

        std::uint64_t occupied = 0, overlaps = 0;
        std::uint32_t wetLayers = 0;
        std::optional<std::uint16_t> wetType;
        bool multipleWetTypes = false;
        if (attributes)
            Require(attributes >= HeaderBytes && attributes <= data.size() &&
                data.size() - attributes >= 16, "MH2O attributes outside chunk");

        if (grid)
            Require(count == 1, "multiple liquid layers cannot be represented safely in the legacy map");

        ++terrain.LiquidCells;
        Require(count <= std::numeric_limits<std::uint32_t>::max() - terrain.LiquidLayers,
            "too many MH2O layers");
        terrain.LiquidLayers += count;
        for (std::uint32_t index = 0; index < count; ++index)
        {
            std::size_t start = instances + index * LayerBytes;
            std::uint16_t type = U16(data, start);
            std::uint16_t format = U16(data, start + 2);
            float minimum = F32(data, start + 4);
            float maximum = F32(data, start + 8);
            Require(minimum <= maximum, "invalid MH2O height range");
            unsigned x = format < 42 ? data[start + 12] : 0;
            unsigned y = format < 42 ? data[start + 13] : 0;
            unsigned width = format < 42 ? data[start + 14] : 8;
            unsigned height = format < 42 ? data[start + 15] : 8;
            Require(width && height && x + width <= 8 && y + height <= 8, "invalid MH2O rectangle");
            std::size_t bitmap = U32(data, start + 16);
            std::size_t vertex = U32(data, start + 20);
            if (bitmap)
                Require(bitmap >= HeaderBytes && bitmap <= data.size() &&
                    (width * height + 7) / 8 <= data.size() - bitmap, "MH2O bitmap outside chunk");

            if (vertex)
                Require(vertex >= HeaderBytes && vertex < data.size(), "MH2O vertex data outside chunk");

            std::uint64_t coverage = 0;
            for (unsigned bit = 0; bit < width * height; ++bit)
            {
                if (bitmap && !(data[bitmap + bit / 8] & (1U << (bit % 8))))
                    continue;

                unsigned square = (y + bit / width) * 8 + x + bit % width;
                coverage |= std::uint64_t(1) << square;
            }
            if (coverage)
            {
                ++wetLayers;
                if (wetType && *wetType != type)
                    multipleWetTypes = true;

                wetType = type;
                overlaps |= occupied & coverage;
                occupied |= coverage;
            }
            terrain.MinLiquidLevel = std::min(terrain.MinLiquidLevel, minimum);
            terrain.MaxLiquidLevel = std::max(terrain.MaxLiquidLevel, maximum);
            if (std::find(terrain.LiquidTypes.begin(), terrain.LiquidTypes.end(), type) == terrain.LiquidTypes.end())
                terrain.LiquidTypes.push_back(type);

            if (std::find(terrain.LiquidFormats.begin(), terrain.LiquidFormats.end(), format) ==
                terrain.LiquidFormats.end())
                terrain.LiquidFormats.push_back(format);

            std::pair pair{type, format};
            if (std::find(terrain.LiquidPairs.begin(), terrain.LiquidPairs.end(), pair) == terrain.LiquidPairs.end())
                terrain.LiquidPairs.push_back(pair);

            if (grid || layers || !resolutions.empty())
            {
                auto resolved = std::find_if(resolutions.begin(), resolutions.end(), [&](auto const& entry)
                    { return entry.Type == type && entry.Raw == format; });
                Require(resolved != resolutions.end() && resolved->Effective == 0,
                    "unverified MH2O vertex format (currently only verified LVF0 is supported)");

                unsigned vertices = (width + 1) * (height + 1);
                Require(vertex >= HeaderBytes && vertex <= data.size() &&
                    vertices * 5 <= data.size() - vertex, "truncated LVF0 height/depth data");
                for (unsigned v = 0; v < vertices; ++v)
                {
                    float value = F32(data, vertex + v * 4);
                    terrain.MinLiquidVertex = std::min(terrain.MinLiquidVertex, value);
                    terrain.MaxLiquidVertex = std::max(terrain.MaxLiquidVertex, value);
                }

                if (layers)
                {
                    LiquidLayer layer{ static_cast<std::uint16_t>(pos / 12), static_cast<std::uint16_t>(index),
                        type, format, resolved->Effective, resolved->SoundBank, static_cast<std::uint8_t>(x),
                        static_cast<std::uint8_t>(y), static_cast<std::uint8_t>(width), static_cast<std::uint8_t>(height),
                        minimum, maximum, coverage, attributes != 0, attributes ? U64(data, attributes) : 0,
                        attributes ? U64(data, attributes + 8) : 0, {}, {} };
                    for (unsigned v = 0; v < vertices; ++v)
                        layer.Heights.push_back(F32(data, vertex + v * 4));

                    auto depth = data.subspan(vertex + vertices * 4, vertices);
                    layer.Depth.assign(depth.begin(), depth.end());
                    layers->push_back(std::move(layer));
                }

                ++terrain.LiquidVertexLayers;
                terrain.LiquidHeightSamples += vertices;
                terrain.LiquidDepthBytes += vertices;
                for (unsigned bit = 0; bit < width * height; ++bit)
                {
                    if (bitmap && !(data[bitmap + bit / 8] & (1U << (bit % 8))))
                        continue;

                    ++terrain.WetSquares;
                    if (grid)
                    {
                        Require(resolved->SoundBank == 0, "only verified water liquid flags can be exported");
                        std::size_t cell = pos / 12;
                        std::size_t cy = (cell / 16) * 8 + y + bit / width;
                        std::size_t cx = (cell % 16) * 8 + x + bit % width;
                        std::size_t sample = std::size_t(bit / width) * (width + 1) + bit % width;
                        grid->LiquidEntries[cell] = type;
                        grid->LiquidFlags[cell] = 1;
                        grid->LiquidHeights[cy * 129 + cx] = F32(data, vertex + sample * 4);
                        grid->HasLiquid = true;
                    }
                }
            }
        }
        if (wetLayers > 1)
            ++terrain.MultiWetLayerCells;

        terrain.OverlappingLiquidSquares += static_cast<std::uint32_t>(std::popcount(overlaps));
        if (multipleWetTypes)
            ++terrain.MultipleWetTypesCells;
    }
    if (!terrain.LiquidLayers)
        terrain.MinLiquidLevel = terrain.MaxLiquidLevel = 0;

    if (!terrain.LiquidVertexLayers)
        terrain.MinLiquidVertex = terrain.MaxLiquidVertex = 0;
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

WdtInventory ReadWdtInventory(Bytes data)
{
    constexpr std::size_t Grid = 64;
    std::size_t offset = 0;
    WdtInventory result{};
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
        else if ((chunk.Is("MODF") || chunk.Is("MWMO")) && !chunk.Data.empty())
            result.HasGlobalWmoChunk = true;
    }

    Require(mphd.size() >= 32 && main.size() == Grid * Grid * 8, "missing or invalid WDT MPHD/MAIN");
    result.Flags = U32(mphd, 0);
    result.HasFileDataIds = (result.Flags & 0x200) != 0;
    Require(result.HasFileDataIds ? maid.size() == Grid * Grid * 32 : maid.empty(),
        "WDT FileDataID MAID absent or inconsistent");
    for (std::size_t tile = 0; tile < Grid * Grid; ++tile)
    {
        if ((U32(main, tile * 8) & 1) == 0)
            continue;
        WdtTileReference row{static_cast<std::uint32_t>(tile % Grid), static_cast<std::uint32_t>(tile / Grid),
            0, 0, 0, 0};
        if (result.HasFileDataIds)
        {
            row.RootAdt = U32(maid, tile * 32);
            row.Obj0Adt = U32(maid, tile * 32 + 4);
            row.Obj1Adt = U32(maid, tile * 32 + 8);
            row.Tex0Adt = U32(maid, tile * 32 + 12);
        }
        if (row.RootAdt)
            ++result.TilesWithRootId;
        result.PresentTiles.push_back(row);
    }
    return result;
}

WdtTile ReadWdtTile(Bytes data, std::uint32_t x, std::uint32_t y)
{
    Require(x < 64 && y < 64, "tile coordinates outside WDT");
    auto inventory = ReadWdtInventory(data);
    Require(inventory.HasFileDataIds, "WDT FileDataID MAID absent");
    auto chosen = std::find_if(inventory.PresentTiles.begin(), inventory.PresentTiles.end(),
        [x,y](auto const& row) { return row.X == x && row.Y == y; });
    Require(chosen != inventory.PresentTiles.end(), "selected WDT tile is absent");
    Require(chosen->RootAdt != 0, "selected WDT tile lacks a root ADT FileDataID");
    return {inventory.Version, inventory.Flags, static_cast<std::uint32_t>(inventory.PresentTiles.size()),
        inventory.TilesWithRootId, chosen->RootAdt, chosen->Obj0Adt, chosen->Obj1Adt, chosen->Tex0Adt};
}

AdtTerrain ReadAdtTerrain(Bytes data, std::optional<TerrainSamplePoint> point,
    std::span<LiquidFormatResolution const> resolutions, TerrainGrid* grid, std::vector<LiquidLayer>* layers,
    ModernTerrainGrid* modern)
{
    Require(!layers || (!grid && !modern && layers->empty()), "liquid layers require an empty separate destination");
    if (modern)
    {
        Require(!grid && !layers && modern->Layers.empty() && modern->FlightBounds.empty(),
            "modern terrain requires an empty separate destination");
        Require(data.size() <= 128 * 1024 * 1024, "modern terrain source exceeds bound");
        layers = &modern->Layers;
    }
    constexpr std::size_t CellHeaderSize = 128;
    constexpr std::uint32_t CellsPerTile = 256;
    constexpr std::uint32_t SamplesPerCell = 145;
    std::size_t offset = 0;
    AdtTerrain result{};
    result.Version = Version(data, offset);
    result.MinHeight = std::numeric_limits<float>::infinity();
    result.MaxHeight = -std::numeric_limits<float>::infinity();
    std::array<bool, CellsPerTile> seen{};
    bool seenMh2o = false;
    std::array<bool, 129 * 129> seenCorners{};
    if (grid)
    {
        *grid = TerrainGrid{};
        grid->LiquidHeights.fill(-500.0f);
    }
    if (point)
        Require(std::isfinite(point->Row) && std::isfinite(point->Column) &&
            point->Row >= 0 && point->Row < 128 && point->Column >= 0 && point->Column < 128,
            "sample outside the selected ADT tile");

    while (offset < data.size())
    {
        Chunk chunk = NextChunk(data, offset);
        if (chunk.Is("MH2O"))
        {
            Require(!seenMh2o, "duplicate ADT MH2O chunk");
            seenMh2o = true;
            InspectMh2o(chunk.Data, result, resolutions, grid, layers);
            continue;
        }

        if (chunk.Is("MFBO") && (grid || modern))
        {
            auto& flight = modern ? modern->FlightBounds : grid->FlightBounds;
            Require(flight.empty() && chunk.Data.size() == 36, "invalid ADT MFBO flight bounds");
            flight.assign(chunk.Data.begin(), chunk.Data.end());
        }

        if (!chunk.Is("MCNK"))
            continue;

        Require(chunk.Data.size() >= CellHeaderSize, "truncated ADT MCNK");
        std::uint32_t x = U32(chunk.Data, 4);
        std::uint32_t y = U32(chunk.Data, 8);
        Require(x < 16 && y < 16 && !seen[y * 16 + x], "invalid or duplicate ADT cell coordinate");
        seen[y * 16 + x] = true;
        if (U32(chunk.Data, 0) & 0x10000)
        {
            if (std::any_of(chunk.Data.begin() + 20, chunk.Data.begin() + 28,
                    [](std::uint8_t bits) { return bits != 0; }))
            {
                ++result.HighResHoleCells;
                bool mixed = false;
                for (unsigned row = 0; row < 8; row += 2)
                {
                    for (unsigned col = 0; col < 8; col += 2)
                    {
                        unsigned first = (chunk.Data[20 + row] >> col) & 3;
                        unsigned second = (chunk.Data[21 + row] >> col) & 3;
                        if (first != second || (first != 0 && first != 3))
                            mixed = true;
                    }
                }
                if (mixed)
                    ++result.HighResUnrepresentableCells;
            }
        }
        else if (U16(chunk.Data, 60))
            ++result.LowResHoleCells;

        if (U32(chunk.Data, 100) > 8)
            ++result.LegacyLiquidCells;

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

        if (modern)
        {
            ModernTerrainCell& cell = modern->Cells[y * 16 + x];
            cell.Area = U32(chunk.Data, 52);
            cell.HighResolutionHoles = (U32(chunk.Data, 0) & 0x10000) != 0;
            cell.HoleBits = cell.HighResolutionHoles ? U64(chunk.Data, 20) : U16(chunk.Data, 60);
            for (std::size_t i = 0; i < cell.Heights.size(); ++i)
                cell.Heights[i] = base + F32(heights, i * 4);
        }

        if (grid)
        {
            std::uint32_t area = U32(chunk.Data, 52);
            Require(area <= 0xFFFF, "ADT area ID cannot be represented in legacy MAPS");
            std::size_t cell = y * 16 + x;
            grid->Area[cell] = static_cast<std::uint16_t>(area);

            std::uint16_t holes = 0;
            if (U32(chunk.Data, 0) & 0x10000)
            {
                for (unsigned row = 0; row < 8; row += 2)
                    for (unsigned col = 0; col < 8; col += 2)
                    {
                        unsigned first = (chunk.Data[20 + row] >> col) & 3;
                        unsigned second = (chunk.Data[21 + row] >> col) & 3;
                        Require(first == second && (first == 0 || first == 3), "lossy high-resolution hole conversion");
                        if (first == 3)
                            holes |= static_cast<std::uint16_t>(1U << ((row / 2) * 4 + col / 2));
                    }
            }
            else
                holes = U16(chunk.Data, 60);

            grid->Holes[cell] = holes;
            grid->HasHoles = grid->HasHoles || holes != 0;

            for (std::size_t row = 0; row <= 8; ++row)
                for (std::size_t col = 0; col <= 8; ++col)
                {
                    std::size_t index = (y * 8 + row) * 129 + x * 8 + col;
                    float height = base + F32(heights, (row * 17 + col) * 4);
                    if (seenCorners[index])
                        Require(std::abs(grid->V9[index] - height) <= 0.01f, "inconsistent shared terrain vertices");

                    grid->V9[index] = height;
                    seenCorners[index] = true;
                }

            for (std::size_t row = 0; row < 8; ++row)
                for (std::size_t col = 0; col < 8; ++col)
                    grid->V8[(y * 8 + row) * 128 + x * 8 + col] = base + F32(heights, (row * 17 + col + 9) * 4);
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
            float height = InterpolateTerrain(row, column, h00, h10, h01, h11, center);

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
    if (grid)
    {
        Require(result.LegacyLiquidCells == 0 && result.HighResUnrepresentableCells == 0 &&
            result.LiquidVertexLayers == result.LiquidLayers, "map export would lose terrain information");
        Require(std::all_of(seenCorners.begin(), seenCorners.end(), [](bool seen) { return seen; }),
            "incomplete terrain grid");
    }
    if (layers)
        Require(result.LegacyLiquidCells == 0 && (modern || result.LiquidLayers != 0) &&
            result.LiquidLayers == layers->size(), "liquid layer export would lose source information");

    return result;
}

namespace
{
void Append16(std::vector<std::uint8_t>& bytes, std::uint16_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
}

void Append32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void Append64(std::vector<std::uint8_t>& bytes, std::uint64_t value)
{
    Append32(bytes, static_cast<std::uint32_t>(value));
    Append32(bytes, static_cast<std::uint32_t>(value >> 32));
}

void AppendFloat(std::vector<std::uint8_t>& bytes, float value)
{
    Require(std::isfinite(value), "nonfinite legacy map value");
    Append32(bytes, std::bit_cast<std::uint32_t>(value));
}

void FourCC(std::vector<std::uint8_t>& bytes, std::string_view text)
{
    bytes.insert(bytes.end(), text.begin(), text.end());
}
}

namespace
{
void ValidateLiquidLayer(LiquidLayer const& layer, LiquidLayer const* previous)
{
    bool sameCell = previous && previous->Cell == layer.Cell;
    Require(!previous || previous->Cell <= layer.Cell, "unordered liquid cell");
    Require(layer.Cell < 256 && layer.Index < 64 && layer.Index == (sameCell ? previous->Index + 1 : 0) &&
        layer.Effective == 0, "invalid liquid layer index or format");
    Require(layer.Width && layer.Height && layer.X + layer.Width <= 8 && layer.Y + layer.Height <= 8 &&
        std::isfinite(layer.Minimum) && std::isfinite(layer.Maximum) && layer.Minimum <= layer.Maximum,
        "invalid liquid layer geometry");
    std::uint64_t allowed = 0;
    for (unsigned y = layer.Y; y < unsigned(layer.Y + layer.Height); ++y)
        for (unsigned x = layer.X; x < unsigned(layer.X + layer.Width); ++x)
            allowed |= std::uint64_t(1) << (y * 8 + x);

    unsigned vertices = (layer.Width + 1) * (layer.Height + 1);
    Require(!(layer.Coverage & ~allowed) && (layer.HasAttributes || (!layer.Fishable && !layer.Deep)) &&
        layer.Heights.size() == vertices && layer.Depth.size() == vertices &&
        std::all_of(layer.Heights.begin(), layer.Heights.end(), [](float v) { return std::isfinite(v); }),
        "invalid liquid layer data");
    Require(!sameCell || (layer.HasAttributes == previous->HasAttributes && layer.Fishable == previous->Fishable &&
        layer.Deep == previous->Deep), "inconsistent liquid cell attributes");
}
}

std::vector<std::uint8_t> SerializeLiquidLayers(std::span<LiquidLayer const> layers,
    std::uint32_t build, std::uint32_t map, std::uint16_t tileX, std::uint16_t tileY,
    std::uint32_t wdt, std::uint32_t root)
{
    Require(build == 71619 && tileX < 64 && tileY < 64 && wdt && root &&
        !layers.empty() && layers.size() <= 16384, "invalid liquid sidecar identity or layer count");
    std::vector<std::uint8_t> out;
    FourCC(out, "MLQ2");
    Append32(out, 1);
    Append32(out, build);
    Append32(out, map);
    Append16(out, tileX);
    Append16(out, tileY);
    Append32(out, wdt);
    Append32(out, root);
    Append32(out, static_cast<std::uint32_t>(layers.size()));
    LiquidLayer const* previous = nullptr;
    for (LiquidLayer const& layer : layers)
    {
        ValidateLiquidLayer(layer, previous);
        previous = &layer;
        unsigned vertices = (layer.Width + 1) * (layer.Height + 1);
        Append16(out, layer.Cell);
        Append16(out, layer.Index);
        Append16(out, layer.Type);
        Append16(out, layer.Raw);
        Append32(out, layer.Effective);
        Append32(out, layer.SoundBank);
        out.insert(out.end(), { layer.X, layer.Y, layer.Width, layer.Height });
        AppendFloat(out, layer.Minimum);
        AppendFloat(out, layer.Maximum);
        Append64(out, layer.Coverage);
        out.insert(out.end(), { static_cast<std::uint8_t>(layer.HasAttributes), 0, 0, 0 });
        Append64(out, layer.Fishable);
        Append64(out, layer.Deep);
        Append32(out, vertices);
        for (float height : layer.Heights)
            AppendFloat(out, height);

        out.insert(out.end(), layer.Depth.begin(), layer.Depth.end());
    }
    return out;
}

std::vector<LiquidLayer> ReadLiquidLayers(Bytes data, std::uint32_t build, std::uint32_t map,
    std::uint16_t tileX, std::uint16_t tileY, std::uint32_t wdt, std::uint32_t root)
{
    Require(data.size() >= 32 && data.size() <= 8 * 1024 * 1024, "invalid liquid sidecar size");
    Require(U32(data, 0) == 0x32514C4D && U32(data, 4) == 1 && build == 71619 &&
        U32(data, 8) == build && U32(data, 12) == map && tileX < 64 && tileY < 64 &&
        U16(data, 16) == tileX && U16(data, 18) == tileY && wdt && root &&
        U32(data, 20) == wdt && U32(data, 24) == root, "invalid liquid sidecar identity");
    unsigned count = U32(data, 28);
    Require(count && count <= 16384 && count <= (data.size() - 32) / 60, "invalid liquid layer count");
    std::vector<LiquidLayer> layers;
    layers.reserve(count);
    std::size_t pos = 32;
    for (unsigned i = 0; i < count; ++i)
    {
        Require(data.size() - pos >= 60, "truncated liquid layer");
        auto header = data.subspan(pos, 60);
        Require(header[36] <= 1 && !header[37] && !header[38] && !header[39], "invalid liquid attribute flag");
        LiquidLayer layer{ U16(header, 0), U16(header, 2), U16(header, 4), U16(header, 6),
            U32(header, 8), U32(header, 12), header[16], header[17], header[18], header[19],
            F32(header, 20), F32(header, 24), U64(header, 28), header[36] != 0,
            U64(header, 40), U64(header, 48), {}, {} };
        unsigned n = U32(header, 56);
        pos += 60;
        Require(n <= 81 && n <= (data.size() - pos) / 5, "truncated or excessive liquid vertices");
        for (unsigned v = 0; v < n; ++v)
            layer.Heights.push_back(F32(data, pos + v * 4));

        pos += n * 4;
        auto depth = data.subspan(pos, n);
        layer.Depth.assign(depth.begin(), depth.end());
        pos += n;
        ValidateLiquidLayer(layer, layers.empty() ? nullptr : &layers.back());
        layers.push_back(std::move(layer));
    }
    Require(pos == data.size(), "trailing liquid sidecar bytes");
    return layers;
}

std::vector<LiquidSquareSample> QueryLiquidLayers(std::span<LiquidLayer const> layers,
    std::uint16_t cell, double column, double row)
{
    Require(cell < 256 && std::isfinite(column) && std::isfinite(row) &&
        column >= 0 && column < 8 && row >= 0 && row < 8, "invalid liquid query coordinate");
    unsigned x = static_cast<unsigned>(column), y = static_cast<unsigned>(row);
    std::uint64_t bit = std::uint64_t(1) << (y * 8 + x);
    std::vector<LiquidSquareSample> result;
    LiquidLayer const* previous = nullptr;
    for (LiquidLayer const& layer : layers)
    {
        ValidateLiquidLayer(layer, previous);
        previous = &layer;
        if (layer.Cell != cell || !(layer.Coverage & bit))
            continue;

        unsigned stride = layer.Width + 1;
        unsigned top = (y - layer.Y) * stride + x - layer.X;
        std::array<unsigned, 4> corners{ top, top + 1, top + stride, top + stride + 1 };
        LiquidSquareSample sample{ layer.Index, layer.Type, layer.Raw, layer.SoundBank, layer.HasAttributes,
            bool(layer.Fishable & bit), bool(layer.Deep & bit), {}, {}, 0 };
        for (unsigned i = 0; i < corners.size(); ++i)
        {
            sample.Heights[i] = layer.Heights[corners[i]];
            sample.Depth[i] = layer.Depth[corners[i]];
        }
        sample.CandidateHeight = std::lerp(
            std::lerp(double(sample.Heights[0]), double(sample.Heights[1]), column - x),
            std::lerp(double(sample.Heights[2]), double(sample.Heights[3]), column - x), row - y);
        result.push_back(sample);
    }
    return result;
}

static bool IsVerifiedDryModernTerrain(std::uint32_t build, std::uint32_t map, std::uint16_t tileX,
    std::uint16_t tileY, std::uint32_t wdt, std::uint32_t root)
{
    return build == 71619 && map == 0 && tileX == 28 && tileY == 28 && wdt == 775971 && root == 777127;
}

std::vector<std::uint8_t> SerializeModernTerrain(ModernTerrainGrid const& grid,
    std::uint32_t build, std::uint32_t map, std::uint16_t tileX, std::uint16_t tileY,
    std::uint32_t wdt, std::uint32_t root)
{
    Require(grid.FlightBounds.empty() || grid.FlightBounds.size() == 36, "invalid modern terrain flight bounds");
    // Empty MLQ2 is not a valid sidecar; only this proven genuinely dry source may omit the section.
    bool const dry = IsVerifiedDryModernTerrain(build, map, tileX, tileY, wdt, root);
    Require(dry == grid.Layers.empty(), "modern terrain dry identity or liquid payload differs");
    std::vector<std::uint8_t> liquid;
    if (!dry)
        liquid = SerializeLiquidLayers(grid.Layers, build, map, tileX, tileY, wdt, root);
    constexpr std::size_t HeaderBytes = 40, CellBytes = 596, MaxBytes = 8 * 1024 * 1024;
    std::size_t size = HeaderBytes + CellBytes * grid.Cells.size() + grid.FlightBounds.size() + liquid.size();
    Require(size <= MaxBytes, "modern terrain container exceeds bound");
    std::vector<std::uint8_t> out;
    out.reserve(size);
    FourCC(out, "MTR2");
    Append32(out, 1);
    Append32(out, build);
    Append32(out, map);
    Append16(out, tileX);
    Append16(out, tileY);
    Append32(out, wdt);
    Append32(out, root);
    Append32(out, static_cast<std::uint32_t>(grid.Cells.size()));
    Append32(out, static_cast<std::uint32_t>(grid.FlightBounds.size()));
    Append32(out, static_cast<std::uint32_t>(liquid.size()));
    for (ModernTerrainCell const& cell : grid.Cells)
    {
        Require(cell.HighResolutionHoles || cell.HoleBits <= 0xFFFF, "invalid low-resolution hole bits");
        Append32(out, cell.Area);
        Append32(out, cell.HighResolutionHoles ? 1 : 0);
        Append64(out, cell.HoleBits);
        for (float height : cell.Heights)
            AppendFloat(out, height);
    }
    out.insert(out.end(), grid.FlightBounds.begin(), grid.FlightBounds.end());
    out.insert(out.end(), liquid.begin(), liquid.end());
    Require(out.size() == size, "invalid modern terrain container size");
    return out;
}

ModernTerrainGrid ReadModernTerrain(Bytes data, std::uint32_t build, std::uint32_t map,
    std::uint16_t tileX, std::uint16_t tileY, std::uint32_t wdt, std::uint32_t root)
{
    constexpr std::size_t HeaderBytes = 40, CellBytes = 596, Cells = 256, MaxBytes = 8 * 1024 * 1024;
    Require(data.size() >= HeaderBytes + CellBytes * Cells && data.size() <= MaxBytes,
        "invalid modern terrain container size");
    Require(U32(data, 0) == 0x3252544D && U32(data, 4) == 1 && build == 71619 &&
        U32(data, 8) == build && U32(data, 12) == map && tileX < 64 && tileY < 64 &&
        U16(data, 16) == tileX && U16(data, 18) == tileY && wdt && root &&
        U32(data, 20) == wdt && U32(data, 24) == root && U32(data, 28) == Cells,
        "invalid modern terrain identity");
    std::size_t flightBytes = U32(data, 32), liquidBytes = U32(data, 36);
    std::size_t pos = HeaderBytes + CellBytes * Cells;
    Require((flightBytes == 0 || flightBytes == 36) && flightBytes <= data.size() - pos &&
        liquidBytes == data.size() - pos - flightBytes, "invalid modern terrain payload lengths");

    bool const dry = IsVerifiedDryModernTerrain(build, map, tileX, tileY, wdt, root);
    Require(dry == (liquidBytes == 0), "modern terrain dry identity or liquid payload differs");
    ModernTerrainGrid grid;
    if (!dry)
        grid.Layers = ReadLiquidLayers(data.subspan(pos + flightBytes, liquidBytes), build, map, tileX, tileY, wdt, root);
    grid.FlightBounds.assign(data.begin() + pos, data.begin() + pos + flightBytes);
    pos = HeaderBytes;
    for (ModernTerrainCell& cell : grid.Cells)
    {
        cell.Area = U32(data, pos);
        std::uint32_t mode = U32(data, pos + 4);
        cell.HoleBits = U64(data, pos + 8);
        Require(mode <= 1 && (mode == 1 || cell.HoleBits <= 0xFFFF), "invalid modern terrain hole bits");
        cell.HighResolutionHoles = mode == 1;
        for (std::size_t i = 0; i < cell.Heights.size(); ++i)
            cell.Heights[i] = F32(data, pos + 16 + i * 4);
        pos += CellBytes;
    }
    return grid;
}

TerrainSample SampleModernTerrain(ModernTerrainGrid const& grid, TerrainSamplePoint point)
{
    Require(std::isfinite(point.Row) && std::isfinite(point.Column) && point.Row >= 0 &&
        point.Row < 128 && point.Column >= 0 && point.Column < 128, "modern terrain sample outside tile");
    auto y = static_cast<std::size_t>(point.Row) / 8, x = static_cast<std::size_t>(point.Column) / 8;
    float row = point.Row - 8 * y, column = point.Column - 8 * x;
    auto r = static_cast<std::size_t>(row), c = static_cast<std::size_t>(column);
    row -= static_cast<float>(r);
    column -= static_cast<float>(c);
    ModernTerrainCell const& cell = grid.Cells[y * 16 + x];
    auto const& h = cell.Heights;
    float height = InterpolateTerrain(row, column, h[r * 17 + c], h[(r + 1) * 17 + c],
        h[r * 17 + c + 1], h[(r + 1) * 17 + c + 1], h[r * 17 + c + 9]);
    Require(std::isfinite(height), "nonfinite modern terrain sample");
    auto bit = cell.HighResolutionHoles ? r * 8 + c : (r / 2) * 4 + c / 2;
    return TerrainSample{ height, cell.Area, (cell.HoleBits & (std::uint64_t(1) << bit)) != 0 };
}

ModernTerrainMesh BuildModernTerrainMesh(ModernTerrainGrid const& grid, std::uint16_t tileX, std::uint16_t tileY)
{
    Require(tileX < 64 && tileY < 64 && grid.Layers.size() <= 16384, "invalid modern mesh tile or layer count");
    ModernTerrainMesh result;
    result.Ground.Vertices.reserve(256 * 145);
    result.Ground.Triangles.reserve(128 * 128 * 4);
    auto position = [&](double column, double row, float height)
    {
        Require(std::isfinite(height), "nonfinite modern mesh vertex");
        return std::array<float, 3>{
            static_cast<float>((32.0 - tileX - column / 128) * 533.33333),
            height,
            static_cast<float>((32.0 - tileY - row / 128) * 533.33333)
        };
    };

    for (std::uint32_t cellIndex = 0; cellIndex < grid.Cells.size(); ++cellIndex)
    {
        ModernTerrainCell const& cell = grid.Cells[cellIndex];
        Require(cell.HighResolutionHoles || cell.HoleBits <= 0xFFFF, "invalid modern mesh hole bits");
        std::uint32_t base = cellIndex * 145;
        unsigned x = cellIndex % 16 * 8, y = cellIndex / 16 * 8;
        // Keep the source's interleaved corner and centre vertices, including cell-border duplicates.
        for (unsigned r = 0; r <= 8; ++r)
        {
            for (unsigned c = 0; c <= 8; ++c)
                result.Ground.Vertices.push_back(position(x + c, y + r, cell.Heights[r * 17 + c]));
            if (r < 8)
                for (unsigned c = 0; c < 8; ++c)
                    result.Ground.Vertices.push_back(position(x + c + 0.5, y + r + 0.5, cell.Heights[r * 17 + c + 9]));
        }
        for (unsigned r = 0; r < 8; ++r)
            for (unsigned c = 0; c < 8; ++c)
            {
                unsigned bit = cell.HighResolutionHoles ? r * 8 + c : (r / 2) * 4 + c / 2;
                if (cell.HoleBits & (std::uint64_t(1) << bit))
                {
                    ++result.HoleSquares;
                    continue;
                }
                std::uint32_t nw = base + r * 17 + c, ne = nw + 1, sw = nw + 17, se = sw + 1, center = nw + 9;
                result.Ground.Triangles.insert(result.Ground.Triangles.end(),
                    { {center, ne, nw}, {sw, center, nw}, {center, se, ne}, {sw, se, center} });
            }
    }

    result.Liquids.reserve(grid.Layers.size());
    LiquidLayer const* previous = nullptr;
    for (std::uint32_t i = 0; i < grid.Layers.size(); ++i)
    {
        LiquidLayer const& layer = grid.Layers[i];
        ValidateLiquidLayer(layer, previous);
        previous = &layer;
        ModernLiquidMesh item;
        item.SourceIndex = i;
        auto& mesh = item.Mesh;
        unsigned x = layer.Cell % 16 * 8 + layer.X, y = layer.Cell / 16 * 8 + layer.Y;
        unsigned stride = layer.Width + 1;
        for (unsigned r = 0; r <= layer.Height; ++r)
            for (unsigned c = 0; c <= layer.Width; ++c)
                mesh.Vertices.push_back(position(x + c, y + r, layer.Heights[r * stride + c]));
        for (unsigned r = 0; r < layer.Height; ++r)
            for (unsigned c = 0; c < layer.Width; ++c)
            {
                unsigned bit = (layer.Y + r) * 8 + layer.X + c;
                if (!(layer.Coverage & (std::uint64_t(1) << bit)))
                    continue;
                std::uint32_t nw = r * stride + c, ne = nw + 1, sw = nw + stride, se = sw + 1;
                mesh.Triangles.insert(mesh.Triangles.end(), { {nw, se, ne}, {nw, sw, se} });
            }
        result.Liquids.push_back(std::move(item));
    }
    return result;
}

std::vector<std::uint8_t> SerializeLegacyMap(TerrainGrid const& grid, std::uint32_t build)
{
    Require(build == 71619, "unverified legacy map source build");
    Require(grid.FlightBounds.empty() || grid.FlightBounds.size() == 36, "invalid flight bounds");
    std::vector<std::uint8_t> area;
    FourCC(area, "AREA");
    Append16(area, 0);
    Append16(area, grid.Area[0]);
    for (auto id : grid.Area)
        Append16(area, id);

    std::vector<std::uint8_t> height;
    FourCC(height, "MHGT");
    Append32(height, grid.FlightBounds.empty() ? 0 : 8);
    auto [lo9, hi9] = std::minmax_element(grid.V9.begin(), grid.V9.end());
    auto [lo8, hi8] = std::minmax_element(grid.V8.begin(), grid.V8.end());
    AppendFloat(height, std::min(*lo9, *lo8));
    AppendFloat(height, std::max(*hi9, *hi8));
    for (float value : grid.V9)
        AppendFloat(height, value);

    for (float value : grid.V8)
        AppendFloat(height, value);

    height.insert(height.end(), grid.FlightBounds.begin(), grid.FlightBounds.end());

    std::vector<std::uint8_t> liquid;
    if (grid.HasLiquid)
    {
        FourCC(liquid, "MLIQ");
        liquid.insert(liquid.end(), {0, 0});
        Append16(liquid, 0);
        // A full tile rectangle keeps the coordinates simple and lossless.
        liquid.insert(liquid.end(), {0, 0, 129, 129});
        AppendFloat(liquid, -500.0f);
        for (auto id : grid.LiquidEntries)
            Append16(liquid, id);

        liquid.insert(liquid.end(), grid.LiquidFlags.begin(), grid.LiquidFlags.end());
        for (float value : grid.LiquidHeights)
            AppendFloat(liquid, value);
    }

    std::vector<std::uint8_t> holes;
    if (grid.HasHoles)
        for (auto bits : grid.Holes)
            Append16(holes, bits);

    std::vector<std::uint8_t> out;
    constexpr std::uint32_t HeaderBytes = 44;
    std::uint32_t pos = HeaderBytes;
    FourCC(out, "MAPS");
    Append32(out, 9);
    Append32(out, build);
    auto appendRange = [&](std::vector<std::uint8_t> const& bytes)
    {
        Append32(out, bytes.empty() ? 0 : pos);
        Append32(out, static_cast<std::uint32_t>(bytes.size()));
        pos += static_cast<std::uint32_t>(bytes.size());
    };
    appendRange(area);
    appendRange(height);
    appendRange(liquid);
    appendRange(holes);
    Require(out.size() == HeaderBytes, "bad legacy map header size");
    for (auto const* block : { &area, &height, &liquid, &holes })
        out.insert(out.end(), block->begin(), block->end());

    Require(out.size() == pos, "bad legacy map output size");
    return out;
}

namespace
{
void AddUnique(std::vector<std::uint32_t>& ids, std::uint32_t id)
{
    Require(id != 0, "zero object FileDataID");
    if (std::find(ids.begin(), ids.end(), id) == ids.end())
        ids.push_back(id);
}

Bytes CheckedSlice(Bytes data, std::size_t offset, std::uint64_t size)
{
    Require(offset <= data.size() && size <= data.size() - offset, "model data outside file");
    return data.subspan(offset, static_cast<std::size_t>(size));
}

bool HasTag(Bytes data, std::string_view tag)
{
    return data.size() >= tag.size() && std::equal(tag.begin(), tag.end(), data.begin());
}

std::uint32_t WmoVersion(Bytes data, std::size_t& offset)
{
    Chunk version = NextChunk(data, offset);
    Require(version.Is("MVER") && version.Data.size() == 4, "missing WMO version");
    std::uint32_t value = U32(version.Data, 0);
    Require(value == 17, "unsupported WMO version");
    return value;
}
}

std::vector<TerrainWorldSamplePoint> ReadTerrainWorldSamples(std::istream& input,
    std::uint32_t tileX, std::uint32_t tileY)
{
    Require(tileX < 64 && tileY < 64, "invalid surface sample tile");
    std::vector<TerrainWorldSamplePoint> points;
    std::set<std::pair<float, float>> unique;
    char line[128]{};
    while (input.getline(line, sizeof(line)))
    {
        std::size_t count = static_cast<std::size_t>(input.gcount()) - (input.eof() ? 0 : 1);
        auto end = line + count;
        auto split = std::find(line, end, ' ');
        float x = 0, y = 0;
        Require(split != line && split != end && split + 1 != end, "invalid surface sample row");
        auto [xEnd, xError] = std::from_chars(line, split, x);
        auto [yEnd, yError] = std::from_chars(split + 1, end, y);
        Require(xError == std::errc{} && yError == std::errc{} && xEnd == split && yEnd == end &&
            std::isfinite(x) && std::isfinite(y) && points.size() < 512 && unique.emplace(x, y).second,
            "invalid or duplicate surface sample XY");
        double row = (32.0 - x / 533.33333 - tileY) * 128;
        double col = (32.0 - y / 533.33333 - tileX) * 128;
        Require(row >= 0 && row < 128 && col >= 0 && col < 128 && float(row) < 128 && float(col) < 128,
            "surface sample outside tile");
        points.push_back({x, y, {float(row), float(col)}});
    }
    Require(input.eof() && !input.bad() && !input.gcount() && !points.empty(),
        "invalid or oversized surface sample input");
    return points;
}

std::vector<std::array<float, 3>> ReadLocalStaticSamples(std::istream& input,
    std::uint32_t tileX, std::uint32_t tileY, std::array<float, 3> const& start)
{
    auto inTile = [&](std::array<float, 3> const& p)
    {
        return std::all_of(p.begin(), p.end(), [](float v) { return std::isfinite(v); }) &&
            std::abs(p[2]) <= 20000 && std::floor(32.0 - p[1] / 533.33333) == tileX &&
            std::floor(32.0 - p[0] / 533.33333) == tileY;
    };
    Require(tileX < 64 && tileY < 64 && inTile(start), "invalid static sample origin");
    std::vector<std::array<float, 3>> points;
    std::set<std::array<float, 3>> unique;
    char line[128]{};
    while (input.getline(line, sizeof(line)))
    {
        auto end = line + static_cast<std::size_t>(input.gcount()) - (input.eof() ? 0 : 1);
        auto pos = line;
        std::array<float, 3> point{};
        for (std::size_t i = 0; i < point.size(); ++i)
        {
            auto next = std::find(pos, end, ' ');
            auto [parsed, error] = std::from_chars(pos, next, point[i]);
            Require(error == std::errc{} && parsed == next && (i == 2 ? next == end : next != end),
                "invalid static XYZ row");
            if (next != end)
                pos = next + 1;
        }
        Require(inTile(point) && points.size() < 512 && unique.insert(point).second &&
            std::hypot(double(point[0]) - start[0], double(point[1]) - start[1],
                double(point[2]) - start[2]) <= 60.0, "invalid static sample scope or duplicate");
        points.push_back(point);
    }
    Require(input.eof() && !input.bad() && !input.gcount() && !points.empty(),
        "invalid or oversized static sample input");
    return points;
}

std::vector<std::uint32_t> ReadDisplayAssetIds(std::istream& input)
{
    constexpr std::size_t MaxIds = 8192;
    std::vector<std::uint32_t> ids;
    std::set<std::uint32_t> unique;
    char line[12]{};
    while (input.getline(line, sizeof(line)))
    {
        std::size_t count = static_cast<std::size_t>(input.gcount()) - (input.eof() ? 0 : 1);
        std::uint32_t id = 0;
        auto [end, error] = std::from_chars(line, line + count, id);
        Require(count && count <= 10 && error == std::errc{} && end == line + count && id &&
            ids.size() < MaxIds && unique.insert(id).second, "invalid or duplicate display asset ID");
        ids.push_back(id);
    }

    Require(input.eof() && !input.bad() && !input.gcount() && !ids.empty(), "invalid or oversized display asset input");
    return ids;
}

std::string_view ClassifyDisplayAssetHeader(Bytes prefix, std::uint64_t logicalSize)
{
    if (prefix.size() != std::min<std::uint64_t>(logicalSize, 12) || prefix.size() < 4)
        return "invalid_header";

    if (HasTag(prefix, "MD20"))
        return logicalSize >= 240 ? "m2_md20" : "invalid_header";

    if (HasTag(prefix, "MD21"))
    {
        if (prefix.size() != 12 || U32(prefix, 4) < 240 || U32(prefix, 4) > logicalSize - 8 ||
            !HasTag(prefix.subspan(8), "MD20"))
            return "invalid_header";

        return "m2_md21";
    }

    if (HasTag(prefix, "REVM") || HasTag(prefix, "MVER"))
    {
        if (prefix.size() != 12 || U32(prefix, 4) != 4)
            return "invalid_header";

        return U32(prefix, 8) == 17 ? "wmo_v17_prefix" : "unknown_header";
    }

    return "unknown_header";
}

ObjectReferences ReadObjectReferences(Bytes data, std::size_t maxPlacements)
{
    std::size_t pos = 0;
    Version(data, pos);
    ObjectReferences references;
    while (pos < data.size())
    {
        Chunk chunk = NextChunk(data, pos);
        bool m2 = chunk.Is("MDDF");
        if (!m2 && !chunk.Is("MODF"))
            continue;

        std::size_t stride = m2 ? 36 : 64;
        Require(chunk.Data.size() % stride == 0, "invalid model placement record length");
        std::size_t existing = std::size_t(references.DoodadCount) + references.WmoCount;
        Require(existing <= maxPlacements && chunk.Data.size() / stride <= maxPlacements - existing,
            "object placement count exceeds bound");
        for (std::size_t offset = 0; offset < chunk.Data.size(); offset += stride)
        {
            for (std::size_t coordinate = 8; coordinate < 32; coordinate += 4)
                F32(chunk.Data, offset + coordinate);

            if (m2)
                ++references.DoodadCount;
            else
            {
                ++references.WmoCount;
                for (std::size_t coordinate = 32; coordinate < 56; coordinate += 4)
                    F32(chunk.Data, offset + coordinate);
            }

            std::uint16_t flags = U16(chunk.Data, offset + (m2 ? 34 : 56));
            if (flags & (m2 ? 0x40 : 0x8))
            {
                std::uint32_t id = U32(chunk.Data, offset);
                AddUnique(m2 ? references.M2Ids : references.WmoIds, id);
                if (m2)
                    references.M2Placements.push_back({id, U32(chunk.Data, offset + 4),
                        {F32(chunk.Data, offset + 8), F32(chunk.Data, offset + 12), F32(chunk.Data, offset + 16)},
                        {F32(chunk.Data, offset + 20), F32(chunk.Data, offset + 24), F32(chunk.Data, offset + 28)},
                        U16(chunk.Data, offset + 32)});
                else
                    references.WmoPlacements.push_back({id, U32(chunk.Data, offset + 4),
                        {F32(chunk.Data, offset + 8), F32(chunk.Data, offset + 12), F32(chunk.Data, offset + 16)},
                        {F32(chunk.Data, offset + 20), F32(chunk.Data, offset + 24), F32(chunk.Data, offset + 28)},
                        {F32(chunk.Data, offset + 32), F32(chunk.Data, offset + 36), F32(chunk.Data, offset + 40)},
                        {F32(chunk.Data, offset + 44), F32(chunk.Data, offset + 48), F32(chunk.Data, offset + 52)},
                        flags, U16(chunk.Data, offset + 58), U16(chunk.Data, offset + 60),
                        U16(chunk.Data, offset + 62)});
            }
            else
                ++references.LegacyNameCount;
        }
    }

    return references;
}

CollisionGeometry ReadM2Collision(Bytes data)
{
    if (HasTag(data, "MD21"))
        data = CheckedSlice(data, 8, U32(data, 4));

    Require(data.size() >= 240 && HasTag(data, "MD20"), "unsupported M2 header");
    std::uint32_t indexCount = U32(data, 216);
    std::uint32_t vertexCount = U32(data, 224);
    Require(indexCount % 3 == 0, "M2 indices are not triangles");
    for (std::size_t position = 188; position < 212; position += 4)
        F32(data, position);

    if (indexCount == 0)
        return {0, 0, 0};

    Bytes indices = CheckedSlice(data, U32(data, 220), std::uint64_t(indexCount) * 2);
    Bytes vertices = CheckedSlice(data, U32(data, 228), std::uint64_t(vertexCount) * 12);
    Require(vertexCount != 0, "M2 collision indices have no vertices");
    for (std::size_t offset = 0; offset < indices.size(); offset += 2)
        Require(U16(indices, offset) < vertexCount, "M2 collision index outside vertices");

    for (std::size_t offset = 0; offset < vertices.size(); offset += 4)
        F32(vertices, offset);

    return {vertexCount, indexCount / 3, 0};
}

WmoRootReference ReadWmoRoot(Bytes data)
{
    std::size_t position = 0;
    WmoVersion(data, position);
    Bytes header;
    Bytes groupIds;
    Bytes groupNames;
    WmoRootReference root{};
    while (position < data.size())
    {
        Chunk chunk = NextChunk(data, position);
        if (chunk.Is("MOHD"))
            SetOnce(header, chunk.Data);
        else if (chunk.Is("GFID"))
            SetOnce(groupIds, chunk.Data);
        else if (chunk.Is("MOGN") && !chunk.Data.empty())
            SetOnce(groupNames, chunk.Data);
        else if (chunk.Is("MODS"))
            root.HasDoodadSets = true;
        else if (chunk.Is("MODD"))
            root.HasDoodadDefinitions = true;
        else if (chunk.Is("MODI"))
            root.HasDoodadFileIds = true;
    }

    Require(header.size() >= 64, "missing WMO MOHD");
    std::uint32_t groups = U32(header, 4);
    Require(groups && groupIds.size() % 4 == 0 && groups <= groupIds.size() / 4, "invalid WMO group FileDataIDs");
    root.Groups = groups;
    root.GroupNames.assign(groupNames.begin(), groupNames.end());
    root.RootId = U32(header, 32);
    root.Flags = U16(header, 60);
    root.NumLod = U16(header, 62);
    root.DoodadDefinitions = U32(header, 20);
    root.DoodadSets = U32(header, 24);
    root.LodGroupSlots = static_cast<std::uint32_t>(groupIds.size() / 4 - groups);
    for (std::uint32_t index = 0; index < groups; ++index)
        if (std::uint32_t id = U32(groupIds, index * 4))
            root.GroupIds.push_back(id);

    Require(!root.GroupIds.empty(), "no readable WMO group references");
    return root;
}

WmoEmbeddedData ReadWmoEmbeddedData(Bytes data, bool preflightAllowShortfall)
{
    auto root = ReadWmoRoot(data);
    std::size_t pos = 0;
    WmoVersion(data, pos);
    Bytes sets, definitions, ids;
    bool legacyNames = false;
    while (pos < data.size())
    {
        Chunk chunk = NextChunk(data, pos);
        if (chunk.Is("MODS") && !chunk.Data.empty())
            SetOnce(sets, chunk.Data);
        else if (chunk.Is("MODD") && !chunk.Data.empty())
            SetOnce(definitions, chunk.Data);
        else if (chunk.Is("MODI") && !chunk.Data.empty())
            SetOnce(ids, chunk.Data);
        else if (chunk.Is("MODN") && !chunk.Data.empty())
            legacyNames = true;
    }
    std::size_t actualCount = definitions.size() / 40;
    bool verifiedCountMismatch = actualCount < root.DoodadDefinitions && ids.size() / 4 == root.DoodadDefinitions;
    // Read-only preflight may inspect a declared count shortfall, but never reconstruct it.
    bool preflightMismatch = preflightAllowShortfall && actualCount < root.DoodadDefinitions && root.DoodadDefinitions <= CollisionPlanBudget::MaxDefinitions;
    if (sets.size() != std::uint64_t(root.DoodadSets) * 32 || definitions.size() % 40 != 0 || ids.size() % 4 != 0 ||
        (actualCount != root.DoodadDefinitions && !verifiedCountMismatch && !preflightMismatch))
        throw std::runtime_error("invalid embedded WMO doodad counts: MODS=" + std::to_string(sets.size()) +
            " declared_sets=" + std::to_string(root.DoodadSets) + " MODD=" + std::to_string(definitions.size()) +
            " declared_defs=" + std::to_string(root.DoodadDefinitions) + " MODI=" + std::to_string(ids.size()));
    Require(definitions.empty() || (!ids.empty() && !legacyNames), "unsupported embedded WMO name references");

    WmoEmbeddedData result;
    for (std::size_t offset = 0; offset < sets.size(); offset += 32)
    {
        std::uint32_t start = U32(sets, offset + 20), count = U32(sets, offset + 24);
        Require(std::uint64_t(start) + count <= actualCount, "WMO doodad set outside actual definitions");
        result.Sets.emplace_back(start, count);
    }
    for (std::size_t offset = 0; offset < definitions.size(); offset += 40)
    {
        auto encoded = U32(definitions, offset);
        auto index = encoded & 0xFFFFFF;
        Require(index < ids.size() / 4, "WMO doodad name index outside MODI");
        WmoEmbeddedDefinition item{U32(ids, index * 4), static_cast<std::uint8_t>(encoded >> 24),
            {F32(definitions, offset + 4), F32(definitions, offset + 8), F32(definitions, offset + 12)},
            {F32(definitions, offset + 16), F32(definitions, offset + 20),
                F32(definitions, offset + 24), F32(definitions, offset + 28)},
            F32(definitions, offset + 32), U32(definitions, offset + 36)};
        double norm = 0;
        for (float component : item.Rotation)
            norm += double(component) * component;
        Require(item.Scale > 0 && std::abs(norm - 1.0) < 0.01, "invalid WMO doodad transform");
        result.Definitions.push_back(item);
    }
    return result;
}

std::vector<std::uint16_t> SelectWmoDoodads(WmoEmbeddedData const& data, std::uint16_t set,
    std::span<std::uint16_t const> references)
{
    Require(set < data.Sets.size(), "WMO doodad set index outside MODS");
    auto contains = [&](std::uint16_t index, std::size_t setIndex)
    {
        auto [start, count] = data.Sets[setIndex];
        return index >= start && index < std::uint64_t(start) + count;
    };
    std::vector<bool> seen(data.Definitions.size());
    std::vector<std::uint16_t> result;
    for (auto index : references)
    {
        Require(index < data.Definitions.size(), "WMO group doodad index outside MODD");
        if ((contains(index, 0) || contains(index, set)) && !seen[index])
        {
            seen[index] = true;
            result.push_back(index);
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

bool ShouldSkipWmoGroup(WmoRootReference const& root, WmoGroupInventory const& group)
{
    if (group.Flags & (0x80 | 0x4000000))
        return true;
    if (group.NameOffset >= root.GroupNames.size())
        return false;
    auto start = root.GroupNames.begin() + group.NameOffset;
    auto end = std::find(start, root.GroupNames.end(), 0);
    Require(end != root.GroupNames.end(), "unterminated WMO group name");
    return std::string_view(reinterpret_cast<char const*>(&*start), end - start) == "antiportal";
}

static void InspectWmoLiquidGrid(Bytes liquid, WmoGroupInventory& inventory)
{
    Require(liquid.size() >= 30, "truncated WMO liquid header");
    std::uint64_t xv = U32(liquid, 0), yv = U32(liquid, 4);
    std::uint64_t xt = U32(liquid, 8), yt = U32(liquid, 12);
    Require(xt && yt && xv == xt + 1 && yv == yt + 1, "invalid WMO liquid dimensions");
    std::uint64_t vertices = xv * yv, tiles = xt * yt;
    Require(vertices <= (liquid.size() - 30) / 8 && 30 + vertices * 8 + tiles == liquid.size(),
        "invalid WMO liquid payload size");
    for (std::size_t field = 16; field < 28; field += 4)
        F32(liquid, field);
    for (std::size_t i = 0; i < vertices; ++i)
        F32(liquid, 34 + i * 8);
    inventory.LiquidTilesX = static_cast<std::uint32_t>(xt);
    inventory.LiquidTilesY = static_cast<std::uint32_t>(yt);
    inventory.LiquidHeights = static_cast<std::uint32_t>(vertices);
    auto flags = liquid.subspan(30 + vertices * 8);
    for (std::uint8_t flag : flags)
    {
        ++inventory.LiquidTileCodes[flag & 0xF];
        inventory.LiquidTileHighFlags |= flag & 0xF0;
    }
    inventory.WetTiles = static_cast<std::uint32_t>(tiles) - inventory.LiquidTileCodes[15];
    // Fingerprint precisely the source bytes representable by native LIQU (not the discarded vertex attributes).
    std::uint64_t fingerprint = 14695981039346656037ULL;
    auto hash = [&](Bytes part)
    {
        for (auto byte : part)
            fingerprint = (fingerprint ^ byte) * 1099511628211ULL;
    };
    hash(liquid.first(30));
    for (std::size_t i = 0; i < vertices; ++i)
        hash(liquid.subspan(34 + i * 8, 4));
    hash(flags);
    inventory.LiquidGridFingerprint = fingerprint;
}

static CollisionGeometry ReadWmoGroupImpl(Bytes data, WmoGroupInventory* inventory,
    std::vector<std::uint8_t>* rawGroup, std::uint32_t liquidType = 0, bool embeddedVerified = false,
    bool legacyDry = false, WmoRootReference const* complexRoot = nullptr)
{
    std::size_t pos = 0;
    WmoVersion(data, pos);
    Chunk group = NextChunk(data, pos);
    Require(group.Is("MOGP") && group.Data.size() >= 68, "missing WMO MOGP header");
    Bytes vertices;
    Bytes indices;
    Bytes indices32;
    Bytes bsp;
    Bytes materials;
    Bytes wideMaterials;
    Bytes bspNodes;
    Bytes doodads;
    Bytes liquid;
    auto collect = [&](Bytes chunks)
    {
        std::size_t offset = 0;
        while (offset < chunks.size())
        {
            Chunk chunk = NextChunk(chunks, offset);
            if (chunk.Is("MOVT"))
                SetOnce(vertices, chunk.Data);
            else if (chunk.Is("MOVI") && !chunk.Data.empty())
                SetOnce(indices, chunk.Data);
            else if (chunk.Is("MOVX") && !chunk.Data.empty())
                SetOnce(indices32, chunk.Data);
            else if (chunk.Is("MOBR") && !chunk.Data.empty())
                SetOnce(bsp, chunk.Data);
            else if (chunk.Is("MOPY") && !chunk.Data.empty())
                SetOnce(materials, chunk.Data);
            else if (chunk.Is("MPY2") && !chunk.Data.empty())
                SetOnce(wideMaterials, chunk.Data);
            else if (chunk.Is("MOBN") && !chunk.Data.empty())
                SetOnce(bspNodes, chunk.Data);
            else if (chunk.Is("MODR") && !chunk.Data.empty())
                SetOnce(doodads, chunk.Data);
            else if (chunk.Is("MLIQ") && !chunk.Data.empty())
                SetOnce(liquid, chunk.Data);
        }
    };
    collect(group.Data.subspan(68));
    collect(data.subspan(pos));

    Require(vertices.size() % 12 == 0, "invalid WMO vertex data");
    Require(indices.empty() || indices32.empty(), "ambiguous WMO indices");
    Require(inventory || (!vertices.empty() && (!indices.empty() || !indices32.empty())),
        "missing WMO geometry");
    std::size_t stride = indices32.empty() ? 2 : 4;
    Bytes selected = indices32.empty() ? indices : indices32;
    Require(selected.size() % (stride * 3) == 0 && bsp.size() % 2 == 0, "invalid WMO triangle or BSP size");
    std::uint32_t vertexCount = static_cast<std::uint32_t>(vertices.size() / 12);
    std::uint32_t triangles = static_cast<std::uint32_t>(selected.size() / (stride * 3));

    for (std::size_t offset = 0; offset < vertices.size(); offset += 4)
        F32(vertices, offset);

    for (std::size_t offset = 0; offset < selected.size(); offset += stride)
        Require((stride == 2 ? U16(selected, offset) : U32(selected, offset)) < vertexCount,
            "WMO triangle index outside vertices");

    for (std::size_t offset = 0; offset < bsp.size(); offset += 2)
        Require(U16(bsp, offset) < triangles, "WMO BSP index outside triangles");

    if (inventory)
    {
        Require(materials.empty() || wideMaterials.empty(), "ambiguous WMO material records");
        bool wide = !wideMaterials.empty();
        Bytes faces = wide ? wideMaterials : materials;
        std::size_t materialStride = wide ? 4 : 2;
        Require(faces.size() == std::uint64_t(triangles) * materialStride, "invalid WMO triangle material count");
        Require(doodads.size() % 2 == 0 && bspNodes.size() % 16 == 0,
            "invalid WMO doodad reference or BSP node count");
        *inventory = {};
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            inventory->Lower[axis] = F32(group.Data, 12 + axis * 4);
            inventory->Upper[axis] = F32(group.Data, 24 + axis * 4);
        }
        inventory->Flags = U32(group.Data, 8);
        inventory->Flags2 = U32(group.Data, 60);
        inventory->NameOffset = U32(group.Data, 0);
        inventory->ParentGroup = U16(group.Data, 64);
        inventory->NextSplitGroup = U16(group.Data, 66);
        inventory->LiquidType = U32(group.Data, 52);
        inventory->GroupId = U32(group.Data, 56);
        inventory->HasLiquid = !liquid.empty();
        if (inventory->HasLiquid)
            InspectWmoLiquidGrid(liquid, *inventory);
        inventory->HasWideIndices = !indices32.empty();
        inventory->HasWideMaterials = wide;
        inventory->DoodadReferences = static_cast<std::uint32_t>(doodads.size() / 2);
        for (std::size_t offset = 0; offset < doodads.size(); offset += 2)
            inventory->DoodadIndices.push_back(U16(doodads, offset));
        inventory->BspNodes = static_cast<std::uint32_t>(bspNodes.size() / 16);
        for (std::size_t offset = 0; offset < faces.size(); offset += materialStride)
        {
            std::uint16_t flags = wide ? U16(faces, offset) : faces[offset];
            std::uint16_t material = wide ? U16(faces, offset + 2) : faces[offset + 1];
            if ((flags & 0x08) || ((flags & 0x20) && !(flags & 0x04)) || material == 255)
                ++inventory->CollisionTriangles;
        }

        std::vector<bool> referenced(triangles);
        for (std::size_t offset = 0; offset < bsp.size(); offset += 2)
        {
            auto id = U16(bsp, offset);
            if (!referenced[id])
            {
                referenced[id] = true;
                ++inventory->BspTriangles;
            }
        }
    }
    Require(!rawGroup || inventory, "missing WMO export inventory");
    if (rawGroup && (!complexRoot || !ShouldSkipWmoGroup(*complexRoot, *inventory)))
    {
        Require(inventory->BspNodes && inventory->BspTriangles && !inventory->HasWideIndices,
            "unsupported WMO collision index layout");
        Require((embeddedVerified || !inventory->DoodadReferences) && !(inventory->Flags & (0x80 | 0x4000000)),
            "WMO group requires unsupported doodad or skip handling");
        Require(liquidType ? inventory->HasLiquid && inventory->LiquidType :
            !inventory->HasLiquid && (!inventory->LiquidType || (legacyDry && inventory->LiquidType == 15)),
            "unsupported WMO liquid layout");
        for (std::size_t pos = 0; pos < bspNodes.size(); pos += 16)
        {
            for (std::size_t child : {2U, 4U})
            {
                std::uint16_t index = U16(bspNodes, pos + child);
                Require(index == 0xFFFF || index < inventory->BspNodes, "WMO BSP child outside nodes");
            }
            Require(std::uint64_t(U32(bspNodes, pos + 8)) + U16(bspNodes, pos + 6) <= bsp.size() / 2,
                "WMO BSP node face range outside references");
            F32(bspNodes, pos + 12);
        }
        for (std::size_t axis = 0; axis < 3; ++axis)
            Require(F32(group.Data, 12 + axis * 4) <= F32(group.Data, 24 + axis * 4), "invalid WMO group bounds");

        auto& bytes = *rawGroup;
        Append32(bytes, inventory->Flags);
        Append32(bytes, inventory->GroupId);
        for (std::size_t field = 12; field < 36; field += 4)
            AppendFloat(bytes, F32(group.Data, field));
        Append32(bytes, liquidType ? 3 : 0); // Liquid type and height/flag grid
        std::vector<bool> referenced(triangles);
        for (std::size_t pos = 0; pos < bsp.size(); pos += 2)
            referenced[U16(bsp, pos)] = true;

        std::uint32_t indexCount = inventory->BspTriangles * 3;
        FourCC(bytes, "GRP ");
        Append32(bytes, 8);
        Append32(bytes, 1);
        Append32(bytes, indexCount);
        FourCC(bytes, "INDX");
        Append32(bytes, 4 + indexCount * 2);
        Append32(bytes, indexCount);
        for (std::size_t tri = 0; tri < referenced.size(); ++tri)
            if (referenced[tri])
                for (std::size_t i = 0; i < 3; ++i)
                    Append16(bytes, U16(indices, (tri * 3 + i) * 2));

        FourCC(bytes, "VERT");
        Append32(bytes, 4 + static_cast<std::uint32_t>(vertices.size()));
        Append32(bytes, vertexCount);
        bytes.insert(bytes.end(), vertices.begin(), vertices.end());
        if (liquidType)
        {
            std::uint64_t liquidVertices = inventory->LiquidHeights;
            std::uint64_t tileCount = std::uint64_t(inventory->LiquidTilesX) * inventory->LiquidTilesY;
            FourCC(bytes, "LIQU");
            Append32(bytes, static_cast<std::uint32_t>(34 + liquidVertices * 4 + tileCount));
            Append32(bytes, liquidType);
            bytes.insert(bytes.end(), liquid.begin(), liquid.begin() + 30);
            for (std::size_t i = 0; i < liquidVertices; ++i)
                AppendFloat(bytes, F32(liquid, 34 + i * 8));
            auto tileData = liquid.subspan(30 + liquidVertices * 8);
            bytes.insert(bytes.end(), tileData.begin(), tileData.end());
        }
    }
    return {vertexCount, triangles, static_cast<std::uint32_t>(bsp.size() / 2)};
}

CollisionGeometry ReadWmoGroup(Bytes data, WmoGroupInventory* inventory)
{
    return ReadWmoGroupImpl(data, inventory, nullptr);
}

static std::uint32_t MapWmoLiquidType(std::uint32_t id, std::uint32_t flags)
{
    if (id >= 21)
        return id;
    switch ((id - 1) & 3)
    {
        case 0: return (flags & 0x80000) ? 14 : 13;
        case 1: return 14;
        case 2: return 19;
        case 3: return 20;
    }
    throw std::runtime_error("invalid WMO liquid ID");
}

std::uint32_t ResolveWmoLiquidType(WmoRootReference const& root, WmoGroupInventory const& group)
{
    Require((root.Flags & 4) && group.HasLiquid && group.LiquidType, "unsupported WMO liquid ID semantics");
    return MapWmoLiquidType(group.LiquidType, group.Flags);
}

std::optional<std::uint32_t> InferLegacyWmoLiquidType(WmoRootReference const& root, WmoGroupInventory const& group)
{
    if ((root.Flags & 4) || !group.HasLiquid || group.LiquidType != 15 || !group.WetTiles)
        return std::nullopt;

    for (std::uint32_t code = 0; code < 15; ++code)
        if (group.LiquidTileCodes[code] == group.WetTiles)
            return MapWmoLiquidType(code + 1, group.Flags);

    return std::nullopt;
}

std::uint32_t VerifyFifthWmoLiquidGroup(WmoRootReference const& root, std::uint32_t sourceId,
    WmoGroupInventory const& group)
{
    Require(!root.Flags && root.Groups == 13 && root.GroupIds.size() == 13 &&
        root.DoodadDefinitions == 451 && root.DoodadSets == 1, "unexpected fifth WMO root");
    for (std::size_t i = 0; i < root.GroupIds.size(); ++i)
        Require(root.GroupIds[i] == 111106 + i, "unexpected fifth WMO group list");
    Require(sourceId >= 111106 && sourceId <= 111118 && group.LiquidType == 15 &&
        !ShouldSkipWmoGroup(root, group) && !group.Flags2, "unexpected fifth WMO liquid group");
    struct Wet { std::uint32_t Id, Flags, X, Y, Count, High; };
    constexpr std::array<Wet, 4> expected{{
        {111107, 14853, 4, 5, 18, 112}, {111108, 14341, 4, 5, 19, 112},
        {111109, 14341, 12, 8, 72, 240}, {111112, 14341, 7, 10, 41, 240}
    }};
    auto wet = std::find_if(expected.begin(), expected.end(), [&](Wet const& e) { return e.Id == sourceId; });
    if (wet == expected.end())
    {
        Require(!group.HasLiquid, "unexpected fifth WMO wet group");
        return 0;
    }
    Require(group.HasLiquid && group.Flags == wet->Flags && group.LiquidTilesX == wet->X &&
        group.LiquidTilesY == wet->Y && group.LiquidHeights == (wet->X + 1) * (wet->Y + 1) &&
        group.WetTiles == wet->Count && group.LiquidTileCodes[0] == wet->Count &&
        group.LiquidTileCodes[15] == wet->X * wet->Y - wet->Count && group.LiquidTileHighFlags == wet->High &&
        InferLegacyWmoLiquidType(root, group) == 13, "fifth WMO liquid evidence differs");
    return 13;
}

std::vector<std::uint8_t> SerializeRawWmo(WmoRootReference const& root, std::span<WmoRawGroupInput const> groups,
    bool embeddedVerified, bool complexVerified, bool fifthLegacyVerified)
{
    Require(root.RootId && root.Groups && groups.size() == root.Groups && root.GroupIds.size() == root.Groups &&
        std::set<std::uint32_t>(root.GroupIds.begin(), root.GroupIds.end()).size() == root.Groups &&
        (embeddedVerified || !root.DoodadDefinitions), "unsupported WMO root for group export");
    std::vector<std::uint8_t> bytes;
    FourCC(bytes, std::string_view("VMAP048\0", 8));
    Append32(bytes, 0); // actual total vertices
    Append32(bytes, 0); // actual output groups
    Append32(bytes, root.RootId);
    std::uint64_t totalVertices = 0;
    std::uint32_t outputGroups = 0;
    Require(!fifthLegacyVerified || (embeddedVerified && !complexVerified), "invalid fifth WMO export mode");
    std::vector<WmoGroupInventory> details;
    std::vector<std::size_t> offsets;
    for (auto const& input : groups)
    {
        std::size_t offset = bytes.size();
        WmoGroupInventory info;
        auto geometry = ReadWmoGroupImpl(input.Data, &info, &bytes, input.LiquidType, embeddedVerified,
            !(root.Flags & 4), complexVerified ? &root : nullptr);
        if (fifthLegacyVerified)
            Require(VerifyFifthWmoLiquidGroup(root, root.GroupIds[details.size()], info) == input.LiquidType,
                "fifth WMO liquid export type mismatch");
        details.push_back(std::move(info));
        bool emitted = bytes.size() != offset;
        offsets.push_back(emitted ? offset : 0);
        if (!emitted)
            continue;
        Require(fifthLegacyVerified || !input.LiquidType || ResolveWmoLiquidType(root, details.back()) == input.LiquidType,
            "WMO liquid ID mismatch");
        totalVertices += geometry.Vertices;
        ++outputGroups;
    }
    Require(outputGroups && totalVertices <= std::numeric_limits<std::uint32_t>::max(), "invalid WMO output counts");
    auto overwrite32 = [&](std::size_t offset, std::uint32_t value)
    {
        for (std::size_t i = 0; i < 4; ++i)
            bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
    };
    if (complexVerified)
    {
        for (std::size_t i = 0; i < details.size(); ++i)
        {
            auto const& info = details[i];
            if (!offsets[i] || !(info.Flags2 & 0x80))
                continue;
            Require(info.ParentGroup < details.size() && info.ParentGroup != i &&
                !(details[info.ParentGroup].Flags2 & 0x80) && details[info.ParentGroup].GroupId,
                "invalid or nested WMO split parent");
            overwrite32(offsets[i] + 4, details[info.ParentGroup].GroupId);
        }
    }
    overwrite32(8, static_cast<std::uint32_t>(totalVertices));
    overwrite32(12, outputGroups);
    return bytes;
}

std::vector<std::uint8_t> SerializeRawSingleWmo(WmoRootReference const& root, Bytes group,
    std::uint32_t liquidType, bool embeddedVerified)
{
    std::array input{WmoRawGroupInput{group, liquidType}};
    return SerializeRawWmo(root, input, embeddedVerified);
}

std::vector<std::uint8_t> SerializeRawM2(Bytes data)
{
    CollisionGeometry geometry = ReadM2Collision(data);
    Require(geometry.Triangles != 0 && geometry.Vertices != 0, "M2 has no collision model");
    if (HasTag(data, "MD21"))
        data = CheckedSlice(data, 8, U32(data, 4));

    std::uint32_t indexCount = geometry.Triangles * 3;
    Bytes indices = CheckedSlice(data, U32(data, 220), std::uint64_t(indexCount) * 2);
    Bytes vertices = CheckedSlice(data, U32(data, 228), std::uint64_t(geometry.Vertices) * 12);

    std::vector<std::uint8_t> bytes;
    FourCC(bytes, std::string_view("VMAP048\0", 8));
    Append32(bytes, geometry.Vertices);
    Append32(bytes, 1);
    for (unsigned field = 0; field < 10; ++field)
        Append32(bytes, 0); // root, flags, group, zero M2 bounding box, liquid flags

    FourCC(bytes, "GRP ");
    Append32(bytes, 8);
    Append32(bytes, 1);
    Append32(bytes, indexCount);
    FourCC(bytes, "INDX");
    Append32(bytes, static_cast<std::uint32_t>(4 + indices.size()));
    Append32(bytes, indexCount);
    // Original extractor writes reversed triangle winding and the original vertex coordinate frame.
    for (std::size_t offset = 0; offset < indices.size(); offset += 6)
    {
        Append16(bytes, U16(indices, offset));
        Append16(bytes, U16(indices, offset + 4));
        Append16(bytes, U16(indices, offset + 2));
    }

    FourCC(bytes, "VERT");
    Append32(bytes, static_cast<std::uint32_t>(4 + vertices.size()));
    Append32(bytes, geometry.Vertices);
    for (std::size_t offset = 0; offset < vertices.size(); offset += 4)
        AppendFloat(bytes, F32(vertices, offset));

    return bytes;
}

std::vector<M2Placement> DeduplicateM2Placements(std::span<M2Placement const> placements)
{
    std::map<std::uint32_t, M2Placement> unique;
    for (M2Placement const& placement : placements)
    {
        Require(placement.FileDataId && placement.UniqueId && placement.Scale, "invalid M2 placement");
        auto [entry, inserted] = unique.emplace(placement.UniqueId, placement);
        Require(inserted || entry->second == placement, "conflicting M2 UniqueId");
    }

    std::vector<M2Placement> result;
    result.reserve(unique.size());
    for (auto const& entry : unique)
        result.push_back(entry.second);

    return result;
}

ObjectTileInventory BuildObjectTileInventory(std::span<ObjectReferences const> sources)
{
    Require(!sources.empty() && sources.size() <= 2, "expected one or two object ADT sources");
    ObjectTileInventory result;
    std::vector<M2Placement> m2;
    std::map<std::uint32_t, WmoPlacement> wmo;
    auto finite = [](auto const& vec)
    {
        return std::all_of(vec.begin(), vec.end(), [](float value) { return std::isfinite(value); });
    };
    for (ObjectReferences const& source : sources)
    {
        Require(!source.LegacyNameCount && source.M2Placements.size() == source.DoodadCount &&
            source.WmoPlacements.size() == source.WmoCount, "unsupported or incomplete object references");
        std::size_t existing = result.M2Source + result.WmoSource;
        Require(existing <= MaxTilePlacements && source.DoodadCount <= MaxTilePlacements - existing &&
            source.WmoCount <= MaxTilePlacements - existing - source.DoodadCount, "tile placement count exceeds bound");
        result.M2Source += source.DoodadCount;
        result.WmoSource += source.WmoCount;
        for (auto const& placement : source.M2Placements)
        {
            Require(finite(placement.Position) && finite(placement.Rotation), "invalid M2 transform");
            m2.push_back(placement);
        }
        for (auto const& placement : source.WmoPlacements)
        {
            Require(placement.FileDataId && placement.UniqueId && (placement.Flags & 8) &&
                (!(placement.Flags & 4) || placement.Scale) && finite(placement.Position) &&
                finite(placement.Rotation) && finite(placement.Lower) && finite(placement.Upper),
                "invalid WMO source placement");
            for (unsigned i = 0; i < 3; ++i)
                Require(placement.Lower[i] <= placement.Upper[i], "invalid WMO placement bounds");

            auto [entry, inserted] = wmo.emplace(placement.UniqueId, placement);
            Require(inserted || entry->second == placement, "conflicting WMO UniqueId");
        }
    }
    result.M2 = DeduplicateM2Placements(m2);
    std::set<std::uint32_t> m2Ids, wmoIds;
    for (auto const& placement : result.M2)
    {
        Require(!wmo.contains(placement.UniqueId), "M2/WMO UniqueId conflict");
        m2Ids.insert(placement.FileDataId);
    }
    for (auto const& [id, placement] : wmo)
    {
        result.Wmo.push_back(placement);
        wmoIds.insert(placement.FileDataId);
    }
    Require(m2Ids.size() + wmoIds.size() <= MaxTileModels, "tile model count exceeds bound");
    return result;
}

std::uint32_t AllocateLocalCollisionId(std::set<std::uint32_t>& occupied, std::uint64_t& next)
{
    Require(next >= 0x80000000ULL, "invalid local collision ID sequence");
    while (next <= std::numeric_limits<std::uint32_t>::max() && occupied.contains(static_cast<std::uint32_t>(next)))
        ++next;

    Require(next <= std::numeric_limits<std::uint32_t>::max(), "local collision ID space exhausted");
    auto id = static_cast<std::uint32_t>(next++);
    occupied.insert(id);
    return id;
}

std::size_t AccountCollisionOutput(std::size_t current, std::size_t additional)
{
    constexpr std::size_t MaxOutput = 64ULL * 1024 * 1024;
    Require(current <= MaxOutput && additional <= MaxOutput - current, "collision output exceeds byte bound");
    return current + additional;
}

std::size_t CollisionPlanBudget::ReadLimit() const
{
    Require(Bytes <= MaxBytes, "invalid collision read budget");
    return std::min(MaxFile, MaxBytes - Bytes);
}

void CollisionPlanBudget::AccountRead(std::size_t bytes)
{
    Require(bytes && bytes <= ReadLimit(), "collision plan source byte bound exceeded");
    Bytes += bytes;
}

void CollisionPlanBudget::AccountRoot(std::size_t groups, std::size_t definitions)
{
    Require(groups && groups <= 64 && Groups <= MaxGroups && groups <= MaxGroups - Groups &&
        Definitions <= MaxDefinitions && definitions <= MaxDefinitions - Definitions, "collision plan root bound exceeded");
    Groups += groups;
    Definitions += definitions;
}

void CollisionPlanBudget::AccountSelected(std::size_t instances)
{
    Require(Selected <= MaxSelected && instances <= MaxSelected - Selected, "collision plan selected bound exceeded");
    Selected += instances;
}

void CollisionPlanBudget::AccountModel()
{
    Require(Models < MaxModels, "collision plan model bound exceeded");
    ++Models;
}

void CollisionPlanBudget::CheckObjects(ObjectTileInventory const& inventory) const
{
    Require(inventory.M2Source <= MaxPlacements && inventory.WmoSource <= MaxPlacements - inventory.M2Source &&
        inventory.Wmo.size() <= MaxParents, "collision plan placement bound exceeded");
}

static std::vector<std::uint8_t> SerializeM2Transform(std::uint32_t uniqueId, std::array<float, 3> const& position,
    std::array<float, 3> const& rotation, float scale, std::uint32_t mapId, std::uint32_t tileX,
    std::uint32_t tileY, std::string_view modelName)
{
    Require(uniqueId && std::isfinite(scale) && scale > 0 && tileX < 64 && tileY < 64, "invalid M2 placement");
    Require(!modelName.empty() && modelName.size() <= 500 && modelName.find_first_of("/\\") == std::string_view::npos,
        "invalid raw model name");
    std::vector<std::uint8_t> bytes;
    Append32(bytes, mapId);
    Append32(bytes, tileX);
    Append32(bytes, tileY);
    Append32(bytes, 1); // MOD_M2, no baked bound or global spawn
    Append16(bytes, 0);
    Append32(bytes, uniqueId);
    for (float value : position)
    {
        Require(std::isfinite(value), "nonfinite M2 position");
        AppendFloat(bytes, value);
    }
    for (float value : rotation)
    {
        Require(std::isfinite(value), "nonfinite M2 rotation");
        AppendFloat(bytes, value);
    }
    AppendFloat(bytes, scale);
    Append32(bytes, static_cast<std::uint32_t>(modelName.size()));
    bytes.insert(bytes.end(), modelName.begin(), modelName.end());
    return bytes;
}

std::vector<std::uint8_t> SerializeSingleM2Placement(M2Placement const& placement,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, std::string_view modelName)
{
    Require(placement.FileDataId && placement.Scale, "invalid M2 source placement");
    return SerializeM2Transform(placement.UniqueId,
        {placement.Position[2], placement.Position[0], placement.Position[1]}, placement.Rotation,
        float(placement.Scale) / 1024.0f, mapId, tileX, tileY, modelName);
}

#ifdef FOREVER_NATIVE_G3D
EmbeddedM2Transform ComputeEmbeddedM2Transform(WmoPlacement const& parent, WmoEmbeddedDefinition const& child)
{
    Require((parent.Flags & 0x8) && !(parent.Flags & ~0xC) && (!(parent.Flags & 4) || parent.Scale == 1024),
        "unsupported embedded M2 parent flags or scale");
    // P1-V7F1: only the actual 7556033 sample permits observed 0x10; its game semantics are not established.
    std::uint32_t supportedFlags = parent.FileDataId == 7962574 ? 0x33 : parent.FileDataId == 7556033 ? 0x13 : 0x3;
    Require(child.FileDataId && !(child.Flags & ~supportedFlags) && std::isfinite(child.Scale) && child.Scale > 0,
        "unsupported embedded M2 child flags or scale");
    G3D::Vector3 parentPos(parent.Position[2], parent.Position[0], parent.Position[1]);
    G3D::Matrix3 parentRot = G3D::Matrix3::fromEulerAnglesZYX(G3D::toRadians(parent.Rotation[1]),
        G3D::toRadians(parent.Rotation[0]), G3D::toRadians(parent.Rotation[2]));
    G3D::Vector3 pos = parentPos + parentRot * G3D::Vector3(child.Position[0], child.Position[1], child.Position[2]);
    G3D::Matrix3 rotation = G3D::Quat(child.Rotation[0], child.Rotation[1], child.Rotation[2], child.Rotation[3])
        .toRotationMatrix() * parentRot;
    float x, y, z;
    rotation.toEulerAnglesXYZ(z, x, y);
    return {{pos.x, pos.y, pos.z}, {G3D::toDegrees(x), G3D::toDegrees(y), G3D::toDegrees(z)}, child.Scale};
}

std::vector<std::uint8_t> SerializeEmbeddedM2Placement(EmbeddedM2Transform const& transform, std::uint32_t uniqueId,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, std::string_view modelName)
{
    return SerializeM2Transform(uniqueId, transform.Position, transform.Rotation, transform.Scale,
        mapId, tileX, tileY, modelName);
}
#endif

std::vector<std::uint8_t> SerializeSingleWmoPlacement(WmoPlacement const& placement,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, std::string_view modelName)
{
    Require(placement.FileDataId && placement.UniqueId && tileX < 64 && tileY < 64 &&
        (placement.Flags & 0x8) && !(placement.Flags & ~0xC) && !((placement.Flags & 4) && !placement.Scale),
        "unsupported WMO placement flags or scale");
    Require(!modelName.empty() && modelName.size() <= 500 && modelName.find_first_of("/\\") == std::string_view::npos,
        "invalid raw model name");
    for (std::size_t axis = 0; axis < 3; ++axis)
        Require(placement.Lower[axis] <= placement.Upper[axis], "invalid WMO placement bounds");

    std::vector<std::uint8_t> bytes;
    Append32(bytes, mapId);
    Append32(bytes, tileX);
    Append32(bytes, tileY);
    Append32(bytes, 4); // MOD_HAS_BOUND, not MOD_M2
    Append16(bytes, placement.NameSet);
    Append32(bytes, placement.UniqueId);
    for (auto axis : {2U, 0U, 1U})
        AppendFloat(bytes, placement.Position[axis]);
    for (auto rotation : placement.Rotation)
        AppendFloat(bytes, rotation);
    AppendFloat(bytes, placement.Flags & 4 ? float(placement.Scale) / 1024.0f : 1.0f);
    for (auto axis : {2U, 0U, 1U})
        AppendFloat(bytes, placement.Lower[axis]);
    for (auto axis : {2U, 0U, 1U})
        AppendFloat(bytes, placement.Upper[axis]);
    Append32(bytes, static_cast<std::uint32_t>(modelName.size()));
    bytes.insert(bytes.end(), modelName.begin(), modelName.end());
    return bytes;
}
