/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Terrain.h"
#include <cmath>
#include <limits>
#include <set>
#include <bit>
#include <cstdint>
#include <functional>
#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <sstream>
#include <string_view>
#include <vector>

namespace
{
using Bytes = std::vector<std::uint8_t>;

void Put(Bytes& bytes, std::size_t offset, std::uint32_t value)
{
    for (std::size_t i = 0; i < 4; ++i)
        bytes.at(offset + i) = static_cast<std::uint8_t>(value >> (i * 8));
}

void Add(Bytes& file, std::string_view fourcc, Bytes const& data)
{
    std::size_t pos = file.size();
    file.resize(pos + 8);
    for (std::size_t i = 0; i < 4; ++i)
        file[pos + i] = static_cast<std::uint8_t>(fourcc[3 - i]);

    Put(file, pos + 4, static_cast<std::uint32_t>(data.size()));
    file.insert(file.end(), data.begin(), data.end());
}

Bytes Header()
{
    Bytes file;
    Bytes version(4);
    Put(version, 0, 18);
    Add(file, "MVER", version);
    return file;
}

Bytes Wdt()
{
    Bytes file = Header();
    Bytes mphd(32);
    Put(mphd, 0, 0x200);
    Add(file, "MPHD", mphd);
    Bytes main(64 * 64 * 8);
    std::size_t tile = 48 * 64 + 32;
    Put(main, tile * 8, 1);
    Add(file, "MAIN", main);
    Bytes maid(64 * 64 * 32);
    Put(maid, tile * 32, 1234);
    Add(file, "MAID", maid);
    return file;
}

Bytes Adt(bool duplicate = false, bool nonfinite = false, bool flat = false)
{
    Bytes file = Header();
    for (std::uint32_t i = 0; i < 256; ++i)
    {
        Bytes cell(128);
        Put(cell, 4, duplicate ? 0 : i % 16);
        Put(cell, 8, duplicate ? 0 : i / 16);
        Put(cell, 52, 12);
        Put(cell, 104, std::bit_cast<std::uint32_t>(-8949.0f));
        Put(cell, 112, std::bit_cast<std::uint32_t>(10.0f));
        Bytes height(145 * 4);
        Put(height, 0, nonfinite ? 0x7FC00000 : std::bit_cast<std::uint32_t>(flat ? 0.0f : 2.0f));
        Add(cell, "MCVT", height);
        Add(file, "MCNK", cell);
    }

    return file;
}

void Reject(std::function<void()> const& run)
{
    try
    {
        run();
    }
    catch (std::runtime_error const&)
    {
        return;
    }

    throw std::runtime_error("invalid terrain fixture was accepted");
}
}

int main()
{
    try
    {
        Bytes wdt = Wdt();
        WdtTile tile = ReadWdtTile(wdt, 32, 48);
        if (tile.RootAdt != 1234 || tile.PresentTiles != 1 || tile.TilesWithRootId != 1)
            throw std::runtime_error("incorrect WDT fixture");

        auto inventory = ReadWdtInventory(wdt);
        if (!inventory.HasFileDataIds || inventory.PresentTiles.size() != 1 || inventory.TilesWithRootId != 1 ||
            inventory.PresentTiles[0].X != 32 || inventory.PresentTiles[0].Y != 48 ||
            inventory.PresentTiles[0].RootAdt != 1234)
            throw std::runtime_error("WDT inventory coordinates or root differs");
        Bytes oldNames = Header();
        Bytes oldMphd(32), oldMain(64 * 64 * 8);
        Add(oldNames, "MPHD", oldMphd);
        Put(oldMain, (48 * 64 + 32) * 8, 1);
        Add(oldNames, "MAIN", oldMain);
        auto noIds = ReadWdtInventory(oldNames);
        if (noIds.HasFileDataIds || noIds.PresentTiles.size() != 1 || noIds.TilesWithRootId ||
            noIds.PresentTiles[0].RootAdt)
            throw std::runtime_error("missing MAID was fabricated");
        Reject([&]() { ReadWdtTile(oldNames, 32, 48); });
        Bytes globalOnly = Header();
        Bytes emptyMain(64 * 64 * 8);
        Add(globalOnly, "MPHD", oldMphd);
        Add(globalOnly, "MAIN", emptyMain);
        Add(globalOnly, "MODF", Bytes{1});
        auto global = ReadWdtInventory(globalOnly);
        if (!global.HasGlobalWmoChunk || !global.PresentTiles.empty() || global.TilesWithRootId)
            throw std::runtime_error("global WMO-only metadata differs");
        Reject([&]() { ReadWdtTile(wdt, 31, 48); });
        Reject([&]() { Bytes bad = wdt; bad.pop_back(); ReadWdtTile(bad, 32, 48); });
        Reject([&]() { Bytes bad = wdt; bad.insert(bad.end(), wdt.begin() + 12, wdt.begin() + 52);
            ReadWdtTile(bad, 32, 48); });

        Bytes adt = Adt();
        AdtTerrain terrain = ReadAdtTerrain(adt);
        if (terrain.Cells != 256 || terrain.HeightSamples != 37120 ||
            terrain.MinHeight != 10.0f || terrain.MaxHeight != 12.0f)
            throw std::runtime_error("incorrect ADT fixture");

        AdtTerrain sample = ReadAdtTerrain(adt, TerrainSamplePoint{0, 0});
        if (!sample.Sample || sample.Sample->Height != 12 || sample.Sample->AreaId != 12 || sample.Sample->Hole)
            throw std::runtime_error("incorrect ADT corner sample");

        AdtTerrain center = ReadAdtTerrain(adt, TerrainSamplePoint{0.5f, 0.5f});
        if (!center.Sample || center.Sample->Height != 10)
            throw std::runtime_error("incorrect ADT center sample");

        Reject([&]() { ReadAdtTerrain(adt, TerrainSamplePoint{128, 0}); });
        Reject([&]() { Bytes bad = adt; bad.pop_back(); ReadAdtTerrain(bad); });
        Reject([]() { ReadAdtTerrain(Adt(true)); });
        Reject([]() { ReadAdtTerrain(Adt(false, true)); });
        Bytes liquid = adt;
        Bytes mh2o(3072 + 24 + 1);
        Put(mh2o, 0, 3072);
        Put(mh2o, 4, 1);
        Put(mh2o, 3072, 1);
        Put(mh2o, 3076, std::bit_cast<std::uint32_t>(5.0f));
        Put(mh2o, 3080, std::bit_cast<std::uint32_t>(5.0f));
        Put(mh2o, 3084, 0x01010000);
        Put(mh2o, 3088, 3096);
        mh2o[3096] = 1;
        Add(liquid, "MH2O", mh2o);
        AdtTerrain wet = ReadAdtTerrain(liquid);
        if (wet.LiquidCells != 1 || wet.LiquidLayers != 1 || wet.LiquidTypes != std::vector<std::uint16_t>{1} ||
            wet.LiquidFormats != std::vector<std::uint16_t>{0} || wet.MinLiquidLevel != 5 || wet.MaxLiquidLevel != 5)
            throw std::runtime_error("incorrect MH2O fixture");

        Bytes layered(3072 + 3 * 24 + 3);
        Put(layered, 0, 3072);
        Put(layered, 4, 3);
        for (std::size_t i = 0; i < 3; ++i)
        {
            auto offset = 3072 + i * 24;
            Put(layered, offset, i == 2 ? 2 : 1);
            Put(layered, offset + 4, std::bit_cast<std::uint32_t>(5.0f));
            Put(layered, offset + 8, std::bit_cast<std::uint32_t>(5.0f));
            Put(layered, offset + 12, 0x01010000 | static_cast<std::uint32_t>(i));
            Put(layered, offset + 16, static_cast<std::uint32_t>(3072 + 72 + i));
            layered[3072 + 72 + i] = i < 2 ? 1 : 0; // third layer metadata exists but has no wet square
        }
        auto inspectLayers = [&](Bytes const& data)
        {
            Bytes contained = adt;
            Add(contained, "MH2O", data);
            return ReadAdtTerrain(contained);
        };
        auto topology = inspectLayers(layered);
        if (topology.MaxLiquidLayersPerCell != 3 || topology.MultiLiquidCells != 1 ||
            topology.MultiWetLayerCells != 1 || topology.OverlappingLiquidSquares || topology.MultipleWetTypesCells)
            throw std::runtime_error("disjoint layer topology mismatch");
        Put(layered, 3072 + 24 + 12, 0x01010000);
        topology = inspectLayers(layered);
        if (topology.OverlappingLiquidSquares != 1 || topology.MultipleWetTypesCells)
            throw std::runtime_error("overlapping same-type layer topology mismatch");
        Put(layered, 3072 + 24, 2);
        topology = inspectLayers(layered);
        if (topology.OverlappingLiquidSquares != 1 || topology.MultipleWetTypesCells != 1)
            throw std::runtime_error("overlapping differing-type layer topology mismatch");
        Reject([&]() { auto bad = layered; Put(bad, 4, 65); inspectLayers(bad); });

        // Preserve all layers, including the third layer's empty coverage, and cell attributes.
        std::size_t vertexStart = layered.size();
        layered.resize(vertexStart + 60 + 16);
        Put(layered, 8, static_cast<std::uint32_t>(vertexStart + 60));
        Put(layered, vertexStart + 60, 0x1234);
        Put(layered, vertexStart + 68, 0x5678);
        for (unsigned i = 0; i < 3; ++i)
        {
            Put(layered, 3072 + i * 24 + 20, static_cast<std::uint32_t>(vertexStart + i * 20));
            for (unsigned v = 0; v < 4; ++v)
            {
                Put(layered, vertexStart + i * 20 + v * 4, std::bit_cast<std::uint32_t>(5.0f + i + v));
                layered[vertexStart + i * 20 + 16 + v] = static_cast<std::uint8_t>(i * 4 + v);
            }
        }
        Bytes layeredAdt = adt;
        Add(layeredAdt, "MH2O", layered);
        std::array<LiquidFormatResolution, 2> layerFormats{{{1, 0, 0, 0}, {2, 0, 0, 1}}};
        std::vector<LiquidLayer> layers;
        ReadAdtTerrain(layeredAdt, std::nullopt, layerFormats, nullptr, &layers);
        if (layers.size() != 3 || layers[0].Coverage != 1 || layers[1].Coverage != 1 || layers[2].Coverage ||
            !layers[2].HasAttributes || layers[2].Fishable != 0x1234 || layers[2].Deep != 0x5678 ||
            layers[2].Heights != std::vector<float>{7, 8, 9, 10} ||
            layers[2].Depth != std::vector<std::uint8_t>{8, 9, 10, 11} || layers[1].SoundBank != 1)
            throw std::runtime_error("liquid layer source values not preserved");

        auto layerBytes = SerializeLiquidLayers(layers, 71619, 1, 30, 12, 782779, 784305);
        if (layerBytes.size() != 32 + 3 * (60 + 20) || std::string(layerBytes.begin(), layerBytes.begin() + 4) != "MLQ2")
            throw std::runtime_error("liquid sidecar wire size or magic mismatch");

        auto readLayers = [&](Bytes const& bytes)
        {
            return ReadLiquidLayers(bytes, 71619, 1, 30, 12, 782779, 784305);
        };
        auto decoded = readLayers(layerBytes);
        if (SerializeLiquidLayers(decoded, 71619, 1, 30, 12, 782779, 784305) != layerBytes)
            throw std::runtime_error("liquid sidecar byte roundtrip mismatch");

        // The modern container must keep cell-local heights, native hole masks, full area IDs, and all liquid layers.
        Bytes modernAdt = layeredAdt;
        constexpr std::size_t FirstCell = 20, SecondCell = FirstCell + 724;
        Put(modernAdt, FirstCell, 0x10000);
        Put(modernAdt, FirstCell + 52, 70000);
        modernAdt[FirstCell + 21] = 4; // high-resolution hole at row 1, column 2 only
        Put(modernAdt, SecondCell + 60, 1); // low-resolution hole covers a 2x2 square
        Bytes flight(36, 9);
        Add(modernAdt, "MFBO", flight);
        auto modernGrid = std::make_unique<ModernTerrainGrid>();
        auto modernSource = ReadAdtTerrain(modernAdt, TerrainSamplePoint{1.25f, 2.25f},
            layerFormats, nullptr, nullptr, modernGrid.get());
        if (!modernSource.Sample || !modernSource.Sample->Hole || modernGrid->Cells[0].Area != 70000 ||
            !modernGrid->Cells[0].HighResolutionHoles || modernGrid->Cells[0].HoleBits != 1024 ||
            modernGrid->Cells[1].HighResolutionHoles || modernGrid->Cells[1].HoleBits != 1 || modernGrid->FlightBounds != flight)
            throw std::runtime_error("modern source terrain collection differs");

        auto modernBytes = SerializeModernTerrain(*modernGrid, 71619, 1, 30, 12, 782779, 784305);
        if (modernBytes.size() != 40 + 596 * 256 + 36 + layerBytes.size() ||
            std::string(modernBytes.begin(), modernBytes.begin() + 4) != "MTR2" ||
            !std::equal(layerBytes.rbegin(), layerBytes.rend(), modernBytes.rbegin()))
            throw std::runtime_error("modern terrain wire format or layer payload differs");
        auto readModern = [](Bytes const& bytes)
        {
            return ReadModernTerrain(bytes, 71619, 1, 30, 12, 782779, 784305);
        };
        auto readBack = std::make_unique<ModernTerrainGrid>(readModern(modernBytes));
        if (SerializeModernTerrain(*readBack, 71619, 1, 30, 12, 782779, 784305) != modernBytes)
            throw std::runtime_error("modern terrain byte roundtrip differs");
        for (TerrainSamplePoint point : { TerrainSamplePoint{0.25f, 0.25f}, TerrainSamplePoint{1.25f, 2.25f},
            TerrainSamplePoint{1.25f, 3.25f}, TerrainSamplePoint{1.75f, 8.75f},
            TerrainSamplePoint{0.75f, 8.25f}, TerrainSamplePoint{127.75f, 127.75f} })
        {
            auto source = ReadAdtTerrain(modernAdt, point, layerFormats).Sample;
            auto candidate = SampleModernTerrain(*readBack, point);
            if (!source || source->Height != candidate.Height || source->AreaId != candidate.AreaId ||
                source->Hole != candidate.Hole)
                throw std::runtime_error("modern terrain sample differs from source ADT");
        }
        auto mesh = BuildModernTerrainMesh(*readBack, 30, 12);
        if (mesh.Ground.Vertices.size() != 37120 || mesh.Ground.Triangles.size() != 65536 - 20 ||
            mesh.HoleSquares != 5 || mesh.Liquids.size() != 3 ||
            mesh.Liquids[0].Mesh.Triangles.size() != 2 || mesh.Liquids[1].Mesh.Triangles.size() != 2 ||
            !mesh.Liquids[2].Mesh.Triangles.empty())
            throw std::runtime_error("modern mesh counts differ");
        auto const& v = mesh.Ground.Vertices;
        auto const& faces = mesh.Ground.Triangles;
        if (std::abs(v[0][0] - 1066.66666f) > 0.001f || std::abs(v[0][2] - 10666.6666f) > 0.002f ||
            v[8][0] != v[145][0] || v[8][2] != v[145][2] || v[8][1] == v[145][1] ||
            faces[0] != std::array<std::uint32_t, 3>{9,1,0} ||
            faces[1] != std::array<std::uint32_t, 3>{17,9,0} ||
            faces[2] != std::array<std::uint32_t, 3>{9,18,1} ||
            faces[3] != std::array<std::uint32_t, 3>{17,18,9})
            throw std::runtime_error("modern mesh coordinates, seam or source faces differ");
        auto checkWinding = [&](ModernMesh const& part)
        {
            for (auto const& face : part.Triangles)
            {
                auto const& a = part.Vertices.at(face[0]);
                auto const& b = part.Vertices.at(face[1]);
                auto const& c = part.Vertices.at(face[2]);
                if ((b[2]-a[2])*(c[0]-a[0]) - (b[0]-a[0])*(c[2]-a[2]) <= 0)
                    throw std::runtime_error("modern mesh winding differs");
            }
        };
        checkWinding(mesh.Ground);
        for (auto const& item : mesh.Liquids)
            checkWinding(item.Mesh);
        if (std::any_of(faces.begin(), faces.end(), [](auto const& face)
            { return std::find(face.begin(), face.end(), 28) != face.end(); }))
            throw std::runtime_error("modern high-resolution hole emitted faces");
        Reject([&]() { BuildModernTerrainMesh(*readBack, 64, 12); });
        Reject([&]() { auto bad = std::make_unique<ModernTerrainGrid>(*readBack);
            bad->Cells[0].Heights[0] = std::numeric_limits<float>::quiet_NaN();
            BuildModernTerrainMesh(*bad, 30, 12); });
        Reject([&]() { auto bad = std::make_unique<ModernTerrainGrid>(*readBack);
            bad->Cells[1].HoleBits = 1ULL << 32; BuildModernTerrainMesh(*bad, 30, 12); });
        Reject([&]() { auto bad = std::make_unique<ModernTerrainGrid>(*readBack);
            bad->Layers[0].Coverage = 2; BuildModernTerrainMesh(*bad, 30, 12); });

        auto drySource = std::make_unique<ModernTerrainGrid>();
        auto dryAdt = ReadAdtTerrain(adt, TerrainSamplePoint{0, 0}, {}, nullptr, nullptr, drySource.get());
        if (dryAdt.LiquidLayers || !drySource->Layers.empty() || !dryAdt.Sample ||
            SampleModernTerrain(*drySource, TerrainSamplePoint{0, 0}).Height != dryAdt.Sample->Height)
            throw std::runtime_error("genuinely dry ADT modern collection differs");
        Reject([&]() { std::vector<LiquidLayer> empty; ReadAdtTerrain(adt, std::nullopt, {}, nullptr, &empty); });
        auto dryModern = std::make_unique<ModernTerrainGrid>(*readBack);
        dryModern->Layers.clear();
        auto dryBytes = SerializeModernTerrain(*dryModern, 71619, 0, 28, 28, 775971, 777127);
        auto dryBack = std::make_unique<ModernTerrainGrid>(ReadModernTerrain(dryBytes, 71619, 0, 28, 28, 775971, 777127));
        if (dryBytes.size() != 40 + 596 * 256 + 36 || !dryBack->Layers.empty() ||
            SerializeModernTerrain(*dryBack, 71619, 0, 28, 28, 775971, 777127) != dryBytes ||
            BuildModernTerrainMesh(*dryBack, 28, 28).Liquids.size() ||
            SampleModernTerrain(*dryBack, TerrainSamplePoint{1.25f, 2.25f}).Hole !=
            SampleModernTerrain(*readBack, TerrainSamplePoint{1.25f, 2.25f}).Hole)
            throw std::runtime_error("verified dry modern terrain roundtrip, mesh or hole differs");
        Reject([&]() { SerializeModernTerrain(*dryModern, 71619, 1, 30, 12, 782779, 784305); });
        Reject([&]() { SerializeModernTerrain(*readBack, 71619, 0, 28, 28, 775971, 777127); });
        Reject([&]() { SerializeLiquidLayers(dryBack->Layers, 71619, 0, 28, 28, 775971, 777127); });
        Reject([&]() { auto bad = modernBytes; bad.resize(40 + 596 * 256 + 36); Put(bad, 36, 0);
            readModern(bad); });
        Reject([&]() { auto bad = dryBytes; Put(bad, 36, 1); bad.push_back(0);
            ReadModernTerrain(bad, 71619, 0, 28, 28, 775971, 777127); });
        Reject([&]() { ReadModernTerrain(dryBytes, 71619, 0, 28, 29, 775971, 777127); });

        Reject([&]() { SampleModernTerrain(*readBack, TerrainSamplePoint{128, 0}); });
        Reject([&]() { SampleModernTerrain(*readBack, TerrainSamplePoint{0, std::numeric_limits<float>::quiet_NaN()}); });
        Reject([&]() { ReadModernTerrain(modernBytes, 71619, 1, 30, 13, 782779, 784305); });
        Reject([&]() { auto bad = modernBytes; bad.pop_back(); readModern(bad); });
        Reject([&]() { auto bad = modernBytes; bad.push_back(0); readModern(bad); });
        Reject([&]() { auto bad = modernBytes; Put(bad, 44, 2); readModern(bad); });
        Reject([&]() { auto bad = modernBytes; Put(bad, 40 + 596 + 12, 1); readModern(bad); });
        Reject([&]() { auto bad = modernBytes; Put(bad, 56, 0x7FC00000); readModern(bad); });
        Reject([&]() { auto bad = modernBytes; Put(bad, 40 + 596 * 256 + 36 + 24, 1); readModern(bad); });
        Reject([&]() { auto oldGrid = std::make_unique<TerrainGrid>();
            ReadAdtTerrain(modernAdt, std::nullopt, layerFormats, oldGrid.get()); });

        auto samples = QueryLiquidLayers(decoded, 0, 0.25, 0.75);
        if (samples.size() != 2 || samples[0].Index != 0 || samples[1].Type != 2 ||
            samples[0].CandidateHeight != 6.75 || samples[1].CandidateHeight != 7.75 ||
            samples[1].Heights != std::array<float, 4>{6, 7, 8, 9} ||
            samples[1].Depth != std::array<std::uint8_t, 4>{4, 5, 6, 7} ||
            !samples[0].HasAttributes || samples[0].Fishable || samples[0].Deep ||
            !QueryLiquidLayers(decoded, 0, 1, 0).empty() || !QueryLiquidLayers(decoded, 1, 0, 0).empty())
            throw std::runtime_error("liquid query fixture mismatch");

        Reject([&]() { QueryLiquidLayers(decoded, 0, 8, 0); });
        Reject([&]() { QueryLiquidLayers(decoded, 256, 0, 0); });
        Reject([&]() { QueryLiquidLayers(decoded, 0, -0.01, 0); });
        Reject([&]() { QueryLiquidLayers(decoded, 0, 0, std::numeric_limits<double>::quiet_NaN()); });
        Reject([&]() { ReadLiquidLayers(layerBytes, 71618, 1, 30, 12, 782779, 784305); });
        Reject([&]() { ReadLiquidLayers(layerBytes, 71619, 0, 30, 12, 782779, 784305); });
        Reject([&]() { ReadLiquidLayers(layerBytes, 71619, 1, 30, 12, 782779, 784306); });
        Reject([&]() { auto bad = layerBytes; bad.pop_back(); readLayers(bad); });
        Reject([&]() { auto bad = layerBytes; bad.push_back(0); readLayers(bad); });
        Reject([&]() { auto bad = layerBytes; bad[32 + 37] = 1; readLayers(bad); });
        Reject([&]() { auto bad = layerBytes; bad[32 + 80 + 2] = 0; readLayers(bad); });
        Reject([&]() { auto bad = layerBytes; bad[32 + 80 + 40] = 0; readLayers(bad); });
        Reject([&]() { auto bad = layerBytes; Put(bad, 32 + 60, 0x7FC00000); readLayers(bad); });
        Reject([&]() { auto bad = layerBytes; Put(bad, 32 + 56, 82); readLayers(bad); });
        Reject([&]() { auto bad = layerBytes; bad[32 + 28] = 2; readLayers(bad); });
        Reject([&]() { SerializeLiquidLayers(layers, 71618, 1, 30, 12, 782779, 784305); });
        Reject([&]() { auto invalid = layers; invalid[0].Coverage = 2;
            SerializeLiquidLayers(invalid, 71619, 1, 30, 12, 782779, 784305); });
        Reject([&]() { auto invalid = layers; invalid[1].Index = 0;
            SerializeLiquidLayers(invalid, 71619, 1, 30, 12, 782779, 784305); });
        Reject([&]() { std::vector<LiquidLayer> invalid;
            ReadAdtTerrain(layeredAdt, std::nullopt, {}, nullptr, &invalid); });
        Reject([&]() { auto bad = layered; bad.resize(vertexStart + 59); Bytes truncated = adt;
            Add(truncated, "MH2O", bad); std::vector<LiquidLayer> invalid;
            ReadAdtTerrain(truncated, std::nullopt, layerFormats, nullptr, &invalid); });

        mh2o.resize(3097 + 20);
        Put(mh2o, 3092, 3097);
        for (std::size_t i = 0; i < 4; ++i)
            Put(mh2o, 3097 + i * 4, std::bit_cast<std::uint32_t>(5.0f));

        Bytes vertices = adt;
        Add(vertices, "MH2O", mh2o);
        LiquidFormatResolution resolution{1, 0, 0};
        AdtTerrain wetVertices = ReadAdtTerrain(vertices, std::nullopt, std::span(&resolution, 1));
        if (wetVertices.LiquidVertexLayers != 1 || wetVertices.LiquidHeightSamples != 4 ||
            wetVertices.LiquidDepthBytes != 4 || wetVertices.WetSquares != 1 ||
            wetVertices.MinLiquidVertex != 5 || wetVertices.MaxLiquidVertex != 5)
            throw std::runtime_error("incorrect MH2O LVF0 fixture");

        Bytes exportData = Adt(false, false, true);
        Add(exportData, "MH2O", mh2o);
        auto grid = std::make_unique<TerrainGrid>();
        AdtTerrain exportTerrain = ReadAdtTerrain(exportData, TerrainSamplePoint{0, 0},
            std::span(&resolution, 1), grid.get());
        Bytes output = SerializeLegacyMap(*grid, 71619);
        Reject([&]() { ReadAdtTerrain(exportData, std::nullopt, {}, grid.get()); });
        ReadAdtTerrain(Adt(false, false, true), std::nullopt, {}, grid.get());
        auto dry = SerializeLegacyMap(*grid, 71619);
        if (grid->HasLiquid || dry.size() >= output.size() ||
            std::any_of(dry.begin() + 28, dry.begin() + 36, [](auto byte) { return byte != 0; }))
            throw std::runtime_error("dry MAPS must omit liquid section");
        ReadAdtTerrain(exportData, TerrainSamplePoint{0, 0}, std::span(&resolution, 1), grid.get());
        if (!exportTerrain.Sample || !grid->HasLiquid || grid->Area[0] != 12 ||
            grid->LiquidEntries[0] != 1 || output.size() != 200028 ||
            output[0] != 'M' || output[1] != 'A' || output[2] != 'P' || output[3] != 'S' || output[4] != 9)
            throw std::runtime_error("legacy MAPS serialization fixture failed");

        Reject([&]() { Bytes bad = adt; Put(mh2o, 0, 4000); Add(bad, "MH2O", mh2o); ReadAdtTerrain(bad); });
        Bytes obj = Header();
        Bytes mddf(36);
        Put(mddf, 0, 234);
        Put(mddf, 4, 42);
        Put(mddf, 32, 1024);
        mddf[34] = 0x40;
        Add(obj, "MDDF", mddf);
        Bytes modf(64);
        Put(modf, 0, 567);
        Put(modf, 4, 43);
        modf[56] = 0xC;
        modf[60] = 7;
        modf[62] = 0;
        modf[63] = 6;
        Add(obj, "MODF", modf);
        ObjectReferences refs = ReadObjectReferences(obj);
        if (refs.DoodadCount != 1 || refs.WmoCount != 1 || refs.LegacyNameCount ||
            refs.M2Ids != std::vector<std::uint32_t>{234} || refs.WmoIds != std::vector<std::uint32_t>{567})
            throw std::runtime_error("incorrect modern placement fixture");

        Bytes placement = SerializeSingleM2Placement(refs.M2Placements.at(0), 0, 32, 48, "FILE000000EA.xxx");
        if (placement.size() != 70 || placement[4] != 32 || placement[8] != 48 || placement[12] != 1 ||
            placement[18] != 42)
            throw std::runtime_error("incorrect single placement serialization");

        auto wmoPlacement = refs.WmoPlacements.at(0);
        Bytes wmoDir = SerializeSingleWmoPlacement(wmoPlacement, 0, 32, 48, "FILE00000237.xxx");
        if (wmoDir.size() != 94 || wmoDir[12] != 4 || wmoDir[16] != 7 || wmoDir[18] != 43 ||
            wmoPlacement.Scale != 1536)
            throw std::runtime_error("incorrect single WMO placement serialization");
        Reject([&]() { auto invalid = wmoPlacement; invalid.Flags |= 1;
            SerializeSingleWmoPlacement(invalid, 0, 32, 48, "FILE00000237.xxx"); });

        M2Placement instance = refs.M2Placements.at(0);
        auto other = instance;
        other.UniqueId += 1;
        std::array repeated{instance, other, instance};
        if (DeduplicateM2Placements(repeated) != std::vector<M2Placement>{instance, other})
            throw std::runtime_error("M2 placement deduplication failed");

        Reject([&]() { auto conflicting = repeated; conflicting[2].Scale += 1; DeduplicateM2Placements(conflicting); });
        std::array objectSources{refs, refs};
        auto objectInventory = BuildObjectTileInventory(objectSources);
        if (objectInventory.M2Source != 2 || objectInventory.WmoSource != 2 ||
            objectInventory.M2 != refs.M2Placements || objectInventory.Wmo != refs.WmoPlacements)
            throw std::runtime_error("tile object duplicate accounting mismatch");

        Reject([&]() { auto bad = objectSources; bad[1].WmoPlacements[0].DoodadSet++;
            BuildObjectTileInventory(bad); });
        Reject([&]() { auto bad = objectSources; bad[1].M2Placements[0].Scale++;
            BuildObjectTileInventory(bad); });
        Reject([&]() { auto bad = refs; bad.WmoPlacements[0].UniqueId = bad.M2Placements[0].UniqueId;
            BuildObjectTileInventory(std::span(&bad, 1)); });
        Reject([&]() { auto bad = refs; bad.WmoPlacements[0].UniqueId = 0;
            BuildObjectTileInventory(std::span(&bad, 1)); });
        Reject([&]() { auto bad = refs; bad.WmoPlacements[0].Scale = 0;
            BuildObjectTileInventory(std::span(&bad, 1)); });
        Reject([&]() { auto bad = refs; bad.WmoPlacements[0].Lower[0] = 1;
            bad.WmoPlacements[0].Upper[0] = 0; BuildObjectTileInventory(std::span(&bad, 1)); });
        Reject([&]() { auto bad = refs; bad.M2Placements[0].Position[0] = std::numeric_limits<float>::quiet_NaN();
            BuildObjectTileInventory(std::span(&bad, 1)); });
        Reject([&]() { auto bad = refs; bad.LegacyNameCount++; BuildObjectTileInventory(std::span(&bad, 1)); });
        Reject([&]() { auto bad = refs; bad.M2Placements.resize(MaxTilePlacements + 1, instance);
            bad.DoodadCount = static_cast<std::uint32_t>(bad.M2Placements.size());
            BuildObjectTileInventory(std::span(&bad, 1)); });
        Reject([&]() { ObjectReferences bad; for (std::uint32_t i = 1; i <= MaxTileModels + 1; ++i)
            { auto p = instance; p.FileDataId = p.UniqueId = i; bad.M2Placements.push_back(p); }
            bad.DoodadCount = static_cast<std::uint32_t>(bad.M2Placements.size());
            BuildObjectTileInventory(std::span(&bad, 1)); });
        std::set<std::uint32_t> occupied{1, 0x80000000U, 0x80000002U};
        std::uint64_t nextId = 0x80000000ULL;
        if (AllocateLocalCollisionId(occupied, nextId) != 0x80000001U ||
            AllocateLocalCollisionId(occupied, nextId) != 0x80000003U)
            throw std::runtime_error("isolated collision ID allocation mismatch");

        nextId = 0xFFFFFFFFULL;
        if (AllocateLocalCollisionId(occupied, nextId) != 0xFFFFFFFFU)
            throw std::runtime_error("last collision ID allocation mismatch");

        Reject([&]() { AllocateLocalCollisionId(occupied, nextId); });
        Reject([&]() { std::uint64_t bad = 1; AllocateLocalCollisionId(occupied, bad); });
        constexpr std::size_t outputCap = 64ULL * 1024 * 1024;
        if (AccountCollisionOutput(outputCap - 1, 1) != outputCap)
            throw std::runtime_error("collision output budget mismatch");

        Reject([&]() { AccountCollisionOutput(outputCap, 1); });
        Reject([&]() { AccountCollisionOutput(outputCap + 1, 0); });
        CollisionPlanBudget budget;
        budget.CheckObjects(objectInventory);
        budget.AccountRead(CollisionPlanBudget::MaxFile);
        budget.AccountRoot(64, 1024);
        budget.AccountRoot(64, 1024);
        budget.AccountSelected(2048);
        for (std::size_t i = 0; i < CollisionPlanBudget::MaxModels; ++i)
            budget.AccountModel();

        if (budget.Groups != 128 || budget.Definitions != 2048 || budget.Selected != 2048 ||
            budget.Models != 512 || budget.ReadLimit() != CollisionPlanBudget::MaxFile)
            throw std::runtime_error("collision plan budget mismatch");

        Reject([&]() { budget.AccountRoot(1, 0); });
        Reject([&]() { budget.AccountSelected(1); });
        Reject([&]() { budget.AccountModel(); });
        Reject([&]() { budget.AccountRead(CollisionPlanBudget::MaxFile + 1); });
        Reject([&]() { CollisionPlanBudget fresh; fresh.AccountRoot(65, 1); });
        Reject([&]() { CollisionPlanBudget fresh; fresh.AccountRead(0); });
        for (unsigned i = 1; i < 4; ++i)
            budget.AccountRead(CollisionPlanBudget::MaxFile);

        if (budget.ReadLimit() != 0)
            throw std::runtime_error("collision byte bound mismatch");

        Reject([&]() { budget.AccountRead(1); });
        Reject([&]() { auto bad = objectInventory; bad.M2Source = 2049; budget.CheckObjects(bad); });
        Reject([&]() { ReadObjectReferences(obj, 1); });
        Reject([&]() { Bytes bad = obj; bad.pop_back(); ReadObjectReferences(bad); });
        Bytes model(282);
        model[0] = 'M';
        model[1] = 'D';
        model[2] = '2';
        model[3] = '0';
        Put(model, 216, 3);
        Put(model, 220, 240);
        Put(model, 224, 3);
        Put(model, 228, 246);
        model[242] = 1;
        model[244] = 2;
        std::istringstream surfaceInput("-1 -1\n-2 -3\n");
        auto xy = ReadTerrainWorldSamples(surfaceInput, 32, 32);
        if (xy.size() != 2 || xy[0].X != -1 || xy[1].Y != -3 || xy[0].Local.Row <= 0)
            throw std::runtime_error("surface sample fixture mismatch");

        for (std::string const& bad : {std::string{}, std::string{"-1 -1\n-1 -1\n"},
            std::string{"-1 nan\n"}, std::string{"-1 1\n"}, std::string{"-1"}, std::string{"-1 -1 x"},
            std::string{"-1 -1\n\n"}, std::string(128, '1'), std::string{"-1 -1\0x", 8}})
            Reject([&]() { std::istringstream stream(bad); ReadTerrainWorldSamples(stream, 32, 32); });

        std::ostringstream tooManySamples;
        for (unsigned i = 1; i <= 513; ++i)
            tooManySamples << -1 << ' ' << -float(i) << '\n';
        Reject([&]() { std::istringstream stream(tooManySamples.str()); ReadTerrainWorldSamples(stream, 32, 32); });

        std::array<float, 3> staticStart{-1, -1, 10};
        std::istringstream staticInput("-1 -1 10\n-1 -1 70\n");
        auto staticPoints = ReadLocalStaticSamples(staticInput, 32, 32, staticStart);
        if (staticPoints.size() != 2 || staticPoints[0][2] != 10 || staticPoints[1][2] != 70)
            throw std::runtime_error("static sample fixture mismatch");

        for (std::string const& bad : {std::string{}, std::string{"-1 -1 10\n-1 -1 10\n"},
            std::string{"-1 -1 nan"}, std::string{"-1 1 10"}, std::string{"-1 -1 70.01"},
            std::string{"-1 -1"}, std::string{"-1 -1 10 1"}, std::string(128, '1')})
            Reject([&]() { std::istringstream stream(bad); ReadLocalStaticSamples(stream, 32, 32, staticStart); });
        Reject([&]() { std::istringstream stream("-1 -1 10"); ReadLocalStaticSamples(stream, 31, 32, staticStart); });
        std::ostringstream tooManyStatic;
        for (unsigned i = 1; i <= 513; ++i)
            tooManyStatic << "-1 -1 " << float(i) / 100 << '\n';
        Reject([&]() { std::istringstream stream(tooManyStatic.str());
            ReadLocalStaticSamples(stream, 32, 32, staticStart); });

        std::istringstream validIds("1\n4294967295\n17\n");
        if (ReadDisplayAssetIds(validIds) != std::vector<std::uint32_t>{1, 4294967295U, 17})
            throw std::runtime_error("display asset ID fixture mismatch");

        for (std::string const& bad : {std::string{}, std::string{"0\n"}, std::string{"1\n1\n"},
            std::string{"4294967296\n"}, std::string{"1234567890123456789\n"}, std::string{" 1\n"},
            std::string{"1x\n"}, std::string{"1\0x\n", 4}, std::string{"1\n\n"}})
            Reject([&]() { std::istringstream stream(bad); ReadDisplayAssetIds(stream); });

        std::ostringstream tooMany;
        for (unsigned i = 1; i <= 8193; ++i)
            tooMany << i << '\n';

        Reject([&]() { std::istringstream stream(tooMany.str()); ReadDisplayAssetIds(stream); });
        std::array<std::uint8_t, 12> m2Header{'M', 'D', '2', '0'};
        std::array<std::uint8_t, 12> wrapped{'M', 'D', '2', '1', 240, 0, 0, 0, 'M', 'D', '2', '0'};
        std::array<std::uint8_t, 12> wmoHeader{'R', 'E', 'V', 'M', 4, 0, 0, 0, 17, 0, 0, 0};
        if (ClassifyDisplayAssetHeader(m2Header, 240) != "m2_md20" ||
            ClassifyDisplayAssetHeader(wrapped, 248) != "m2_md21" ||
            ClassifyDisplayAssetHeader(wmoHeader, 12) != "wmo_v17_prefix" ||
            ClassifyDisplayAssetHeader(wrapped, 247) != "invalid_header" ||
            ClassifyDisplayAssetHeader(std::span(m2Header).first(4), 240) != "invalid_header" ||
            ClassifyDisplayAssetHeader(m2Header, 239) != "invalid_header")
            throw std::runtime_error("display asset prefix classification mismatch");

        wrapped[8] = 'X';
        wmoHeader[8] = 18;
        if (ClassifyDisplayAssetHeader(wrapped, 248) != "invalid_header" ||
            ClassifyDisplayAssetHeader(wmoHeader, 12) != "unknown_header")
            throw std::runtime_error("malformed display asset prefix accepted");

        CollisionGeometry m2 = ReadM2Collision(model);
        if (m2.Vertices != 3 || m2.Triangles != 1)
            throw std::runtime_error("incorrect M2 fixture");

        Bytes raw = SerializeRawM2(model);
        if (raw.size() != 138 || raw[0] != 'V' || raw[1] != 'M' || raw[2] != 'A' ||
            raw[3] != 'P' || raw[4] != '0' || raw[5] != '4' || raw[6] != '8' || raw[7] != 0)
            throw std::runtime_error("incorrect raw VMAP M2 fixture");

        Reject([&]() { Bytes bad = model; bad[244] = 3; ReadM2Collision(bad); });

        Bytes wmo;
        Bytes wmoVersion(4);
        Put(wmoVersion, 0, 17);
        Add(wmo, "MVER", wmoVersion);
        Bytes mohd(64);
        Put(mohd, 4, 1);
        Add(wmo, "MOHD", mohd);
        Bytes gfid(4);
        Put(gfid, 0, 1234);
        Add(wmo, "GFID", gfid);
        WmoRootReference root = ReadWmoRoot(wmo);
        if (root.Groups != 1 || root.GroupIds != std::vector<std::uint32_t>{1234})
            throw std::runtime_error("incorrect WMO group reference fixture");

        Bytes embeddedRoot;
        Add(embeddedRoot, "MVER", wmoVersion);
        auto embeddedHeader = mohd;
        Put(embeddedHeader, 20, 2);
        Put(embeddedHeader, 24, 1);
        Add(embeddedRoot, "MOHD", embeddedHeader);
        Add(embeddedRoot, "GFID", gfid);
        Bytes sets(32);
        Put(sets, 20, 1);
        Put(sets, 24, 1);
        Add(embeddedRoot, "MODS", sets);
        Bytes idBytes(8);
        Put(idBytes, 0, 111);
        Put(idBytes, 4, 222);
        Add(embeddedRoot, "MODI", idBytes);
        Bytes definitions(80);
        Put(definitions, 28, 0x3F800000);
        Put(definitions, 32, 0x3F800000);
        Put(definitions, 40, 1);
        Put(definitions, 68, 0x3F800000);
        Put(definitions, 72, 0x3F800000);
        Add(embeddedRoot, "MODD", definitions);
        auto embedded = ReadWmoEmbeddedData(embeddedRoot);
        std::array<std::uint16_t, 3> doodadRefs{0, 1, 1};
        if (embedded.Definitions.at(1).FileDataId != 222 ||
            SelectWmoDoodads(embedded, 0, doodadRefs) != std::vector<std::uint16_t>{1})
            throw std::runtime_error("incorrect WMO embedded set selection");
        Reject([&]() { SelectWmoDoodads(embedded, 1, doodadRefs); });
        auto multipleSets = embedded;
        multipleSets.Sets.emplace_back(0, 1);
        if (SelectWmoDoodads(multipleSets, 1, doodadRefs) != std::vector<std::uint16_t>{0, 1})
            throw std::runtime_error("modern WMO set zero union failed");
        Reject([&]() { auto bad = doodadRefs; bad[2] = 2; SelectWmoDoodads(embedded, 0, bad); });
        Reject([&]() { auto bad = embeddedRoot; Put(bad, bad.size() - 8, 0); ReadWmoEmbeddedData(bad); });
        Bytes mismatchRoot;
        Add(mismatchRoot, "MVER", wmoVersion);
        Put(embeddedHeader, 20, 3);
        Add(mismatchRoot, "MOHD", embeddedHeader);
        Add(mismatchRoot, "GFID", gfid);
        Add(mismatchRoot, "MODS", sets);
        idBytes.resize(12);
        Put(idBytes, 8, 333);
        Add(mismatchRoot, "MODI", idBytes);
        Add(mismatchRoot, "MODD", definitions);
        if (ReadWmoEmbeddedData(mismatchRoot).Definitions.size() != 2)
            throw std::runtime_error("incorrect actual MODD count handling");

        auto shortfall = [&](std::uint32_t declared, Bytes sourceSets)
        {
            Bytes result;
            Add(result, "MVER", wmoVersion);
            Put(embeddedHeader, 20, declared);
            Add(result, "MOHD", embeddedHeader);
            Add(result, "GFID", gfid);
            Add(result, "MODS", sourceSets);
            Add(result, "MODI", Bytes(idBytes.begin(), idBytes.begin() + 8));
            Add(result, "MODD", definitions);
            return result;
        };
        auto shortRoot = shortfall(3, sets);
        Reject([&]() { ReadWmoEmbeddedData(shortRoot); });
        if (ReadWmoEmbeddedData(shortRoot, true).Definitions.size() != 2 ||
            ReadWmoEmbeddedData(shortfall(4, sets), true).Definitions.size() != 2)
            throw std::runtime_error("preflight definition shortfall changed actual records");

        Reject([&]() { auto invalidSets = sets; Put(invalidSets, 24, 3);
            ReadWmoEmbeddedData(shortfall(3, invalidSets), true); });
        Reject([&]() { ReadWmoEmbeddedData(shortfall(2049, sets), true); });

        Bytes group;
        Add(group, "MVER", wmoVersion);
        Bytes mogp(68);
        Add(mogp, "MOVT", Bytes(36));
        Add(mogp, "MOVI", Bytes{0, 0, 1, 0, 2, 0});
        Add(mogp, "MOBR", Bytes{0, 0});
        Add(group, "MOGP", mogp);
        CollisionGeometry wmoGeometry = ReadWmoGroup(group);
        if (wmoGeometry.Vertices != 3 || wmoGeometry.Triangles != 1 || wmoGeometry.BspReferences != 1)
            throw std::runtime_error("incorrect WMO group geometry fixture");

        Reject([&]() { Bytes bad = group; bad[bad.size() - 2] = 1; ReadWmoGroup(bad); });
        Bytes classified;
        Add(classified, "MVER", wmoVersion);
        Bytes classifiedHeader(68);
        // Bounds are source-local MOGP fields, not ADT placement bounds.
        Put(classifiedHeader, 12, std::bit_cast<std::uint32_t>(-2.f));
        Put(classifiedHeader, 16, std::bit_cast<std::uint32_t>(-3.f));
        Put(classifiedHeader, 20, std::bit_cast<std::uint32_t>(-4.f));
        Put(classifiedHeader, 24, std::bit_cast<std::uint32_t>(5.f));
        Put(classifiedHeader, 28, std::bit_cast<std::uint32_t>(6.f));
        Put(classifiedHeader, 32, std::bit_cast<std::uint32_t>(7.f));
        Add(classifiedHeader, "MOVT", Bytes(36));
        Add(classifiedHeader, "MOVI", Bytes{0, 0, 1, 0, 2, 0, 0, 0, 1, 0, 2, 0, 0, 0, 1, 0, 2, 0});
        Add(classifiedHeader, "MOPY", Bytes{0x08, 1, 0x24, 1, 0, 255});
        Add(classifiedHeader, "MODR", Bytes{2, 0});
        Add(classified, "MOGP", classifiedHeader);
        WmoGroupInventory details;
        if (ReadWmoGroup(classified, &details).Triangles != 3 || details.CollisionTriangles != 2 ||
            details.DoodadReferences != 1 || details.Lower != std::array<float, 3>{-2.f,-3.f,-4.f} ||
            details.Upper != std::array<float, 3>{5.f,6.f,7.f})
            throw std::runtime_error("incorrect WMO collision candidate classification or source bounds");

        Bytes modern;
        Add(modern, "MVER", wmoVersion);
        Bytes modernHeader(68);
        Add(modernHeader, "MOVT", Bytes(36));
        Add(modernHeader, "MOVI", Bytes{0, 0, 1, 0, 2, 0, 0, 0, 1, 0, 2, 0});
        Add(modernHeader, "MPY2", Bytes{0x08, 0, 1, 0, 0x24, 0, 0, 1});
        Add(modernHeader, "MOBR", Bytes{0, 0, 0, 0, 1, 0});
        Add(modernHeader, "MOBN", Bytes(16));
        Add(modern, "MOGP", modernHeader);
        if (ReadWmoGroup(modern, &details).BspReferences != 3 || !details.HasWideMaterials ||
            details.CollisionTriangles != 1 || details.BspTriangles != 2 || details.BspNodes != 1)
            throw std::runtime_error("incorrect modern WMO MPY2 and unique BSP triangle count");

        Reject([&]() { Bytes bad; Add(bad, "MVER", wmoVersion); auto both = modernHeader;
            Add(both, "MOPY", Bytes{0, 0, 0, 0}); Add(bad, "MOGP", both); ReadWmoGroup(bad, &details); });

        Bytes dryGroup;
        Add(dryGroup, "MVER", wmoVersion);
        Bytes dryHeader(68);
        Put(dryHeader, 56, 99);
        Add(dryHeader, "MOVT", Bytes(36));
        Add(dryHeader, "MOVI", Bytes{0, 0, 1, 0, 2, 0, 0, 0, 1, 0, 2, 0});
        Add(dryHeader, "MOPY", Bytes{0, 0, 0, 0});
        Add(dryHeader, "MOBR", Bytes{0, 0, 0, 0});
        Bytes node(16);
        node[2] = node[3] = node[4] = node[5] = 255;
        node[6] = 2;
        Add(dryHeader, "MOBN", node);
        Add(dryGroup, "MOGP", dryHeader);
        root.RootId = 64;
        auto wmoRaw = SerializeRawSingleWmo(root, dryGroup);
        if (wmoRaw.size() != 138 || wmoRaw[16] != 64 || wmoRaw[24] != 99 || wmoRaw[80] != 3)
            throw std::runtime_error("incorrect raw single WMO fixture");
        Reject([&]() { auto bad = dryGroup; bad[bad.size() - 10] = 3; SerializeRawSingleWmo(root, bad); });
        Reject([&]() { auto bad = dryGroup; bad[bad.size() - 14] = 1; bad[bad.size() - 13] = 0;
            SerializeRawSingleWmo(root, bad); });

        auto multiRoot = root;
        multiRoot.Groups = 2;
        multiRoot.GroupIds.push_back(1235);
        std::array groupInputs{WmoRawGroupInput{dryGroup, 0}, WmoRawGroupInput{dryGroup, 0}};
        auto multiRaw = SerializeRawWmo(multiRoot, groupInputs);
        if (multiRaw.size() != 20 + 2 * (wmoRaw.size() - 20) || multiRaw[8] != 6 || multiRaw[12] != 2)
            throw std::runtime_error("incorrect multi-group WMO raw geometry");
        Reject([&]() { SerializeRawWmo(multiRoot, std::span(groupInputs).first(1)); });

        auto splitRoot = multiRoot;
        splitRoot.Groups = 3;
        splitRoot.GroupIds.push_back(1236);
        auto splitHeader = dryHeader;
        Put(splitHeader, 56, 0);
        Put(splitHeader, 60, 0x80);
        Put(splitHeader, 64, 0);
        Bytes splitGroup;
        Add(splitGroup, "MVER", wmoVersion);
        Add(splitGroup, "MOGP", splitHeader);
        auto skippedHeader = dryHeader;
        Put(skippedHeader, 8, 0x80);
        Bytes skippedGroup;
        Add(skippedGroup, "MVER", wmoVersion);
        Add(skippedGroup, "MOGP", skippedHeader);
        std::array complexInputs{WmoRawGroupInput{dryGroup, 0}, WmoRawGroupInput{splitGroup, 0},
            WmoRawGroupInput{skippedGroup, 0}};
        auto complexRaw = SerializeRawWmo(splitRoot, complexInputs, true, true);
        if (complexRaw.size() != multiRaw.size() || complexRaw[12] != 2 || complexRaw[wmoRaw.size() + 4] != 99)
            throw std::runtime_error("incorrect complex WMO split/skip serialization");
        Reject([&]() { auto invalidHeader = splitHeader; Put(invalidHeader, 64, 3); Bytes invalidGroup;
            Add(invalidGroup, "MVER", wmoVersion); Add(invalidGroup, "MOGP", invalidHeader);
            auto invalidInputs = complexInputs; invalidInputs[1].Data = invalidGroup;
            SerializeRawWmo(splitRoot, invalidInputs, true, true); });

        Bytes parentGroup;
        Add(parentGroup, "MVER", wmoVersion);
        auto parentHeader = dryHeader;
        Put(parentHeader, 52, 15);
        Add(parentHeader, "MODR", Bytes{0, 0});
        Add(parentGroup, "MOGP", parentHeader);
        auto parentRoot = root;
        parentRoot.DoodadDefinitions = 1;
        Reject([&]() { SerializeRawSingleWmo(parentRoot, parentGroup); });
        if (SerializeRawSingleWmo(parentRoot, parentGroup, 0, true) != wmoRaw)
            throw std::runtime_error("incorrect verified embedded WMO parent geometry");
        Reject([&]() { auto bad = parentRoot; bad.Flags = 4; SerializeRawSingleWmo(bad, parentGroup, 0, true); });

        Bytes wetGroup;
        Add(wetGroup, "MVER", wmoVersion);
        auto wetHeader = dryHeader;
        Put(wetHeader, 52, 13);
        Bytes liquidGrid(30 + 32 + 1);
        Put(liquidGrid, 0, 2);
        Put(liquidGrid, 4, 2);
        Put(liquidGrid, 8, 1);
        Put(liquidGrid, 12, 1);
        Add(wetHeader, "MLIQ", liquidGrid);
        Add(wetGroup, "MOGP", wetHeader);
        root.Flags = 5;
        auto wetRaw = SerializeRawSingleWmo(root, wetGroup, 13);
        if (wetRaw.size() != wmoRaw.size() + 59 || wetRaw[52] != 3 || wetRaw[wmoRaw.size()] != 'L')
            throw std::runtime_error("incorrect raw WMO liquid fixture");
        ReadWmoGroup(wetGroup, &details);
        if (details.LiquidTilesX != 1 || details.LiquidTilesY != 1 || details.LiquidHeights != 4
            || details.WetTiles != 1 || details.LiquidTileCodes[0] != 1 || details.LiquidTileHighFlags)
            throw std::runtime_error("incorrect WMO liquid grid inventory");
        auto legacyRoot = root;
        legacyRoot.Flags = 0;
        auto legacyGrid = [&](std::array<std::uint8_t, 3> flags)
        {
            Bytes header = dryHeader;
            Put(header, 52, 15);
            Bytes grid(30 + 8 * 8 + 3);
            Put(grid, 0, 4);
            Put(grid, 4, 2);
            Put(grid, 8, 3);
            Put(grid, 12, 1);
            std::copy(flags.begin(), flags.end(), grid.end() - flags.size());
            Add(header, "MLIQ", grid);
            Bytes result;
            Add(result, "MVER", wmoVersion);
            Add(result, "MOGP", header);
            WmoGroupInventory info;
            ReadWmoGroup(result, &info);
            return info;
        };
        auto uniform = legacyGrid({0xA0, 0x10, 0x0F});
        if (uniform.LiquidTileCodes[0] != 2 || uniform.LiquidTileCodes[15] != 1 || uniform.WetTiles != 2 ||
            uniform.LiquidTileHighFlags != 0xB0 || InferLegacyWmoLiquidType(legacyRoot, uniform) != 13 ||
            InferLegacyWmoLiquidType(root, uniform) || InferLegacyWmoLiquidType(legacyRoot, details))
            throw std::runtime_error("incorrect legacy uniform liquid evidence");
        uniform.Flags |= 0x80000;
        if (InferLegacyWmoLiquidType(legacyRoot, uniform) != 14 ||
            InferLegacyWmoLiquidType(legacyRoot, legacyGrid({2, 2, 15})) != 19 ||
            InferLegacyWmoLiquidType(legacyRoot, legacyGrid({0, 4, 15})) ||
            InferLegacyWmoLiquidType(legacyRoot, legacyGrid({15, 15, 15})) ||
            InferLegacyWmoLiquidType(legacyRoot, WmoGroupInventory{}))
            throw std::runtime_error("ambiguous legacy liquid code accepted or wrong mapping");
        Reject([&]() { ResolveWmoLiquidType(legacyRoot, uniform); });
        auto fifthRoot = legacyRoot;
        fifthRoot.Groups = 13;
        fifthRoot.DoodadDefinitions = 451;
        fifthRoot.DoodadSets = 1;
        fifthRoot.GroupIds.clear();
        for (std::uint32_t id = 111106; id <= 111118; ++id)
            fifthRoot.GroupIds.push_back(id);
        std::vector<Bytes> fifthGroups;
        std::vector<WmoRawGroupInput> fifthInputs;
        for (std::uint32_t id : fifthRoot.GroupIds)
        {
            auto header = dryHeader;
            Put(header, 52, 15);
            std::uint32_t type = 0;
            std::array<std::uint32_t, 4> wet{};
            if (id == 111107) wet = {14853, 4, 5, 18};
            if (id == 111108) wet = {14341, 4, 5, 19};
            if (id == 111109) wet = {14341, 12, 8, 72};
            if (id == 111112) wet = {14341, 7, 10, 41};
            if (wet[0])
            {
                auto [flags, x, y, count] = wet;
                Put(header, 8, flags);
                Bytes grid(30 + 8 * (x+1) * (y+1) + x*y);
                Put(grid, 0, x+1);
                Put(grid, 4, y+1);
                Put(grid, 8, x);
                Put(grid, 12, y);
                std::fill(grid.end() - x*y, grid.end() - x*y + count, id < 111109 ? 0x70 : 0xF0);
                std::fill(grid.end() - x*y + count, grid.end(), 0x0F);
                Add(header, "MLIQ", grid);
                type = 13;
            }
            Bytes bytes;
            Add(bytes, "MVER", wmoVersion);
            Add(bytes, "MOGP", header);
            fifthGroups.push_back(std::move(bytes));
            fifthInputs.push_back({fifthGroups.back(), type});
        }
        auto fifthRaw = SerializeRawWmo(fifthRoot, fifthInputs, true, false, true);
        if (fifthRaw[12] != 13)
            throw std::runtime_error("incorrect fifth WMO group count");
        Reject([&]() { SerializeRawWmo(fifthRoot, fifthInputs, true); });
        Reject([&]() { SerializeRawWmo(fifthRoot, fifthInputs, false, false, true); });
        Reject([&]() { auto wrong = fifthRoot; wrong.GroupIds[1] = 999;
            SerializeRawWmo(wrong, fifthInputs, true, false, true); });
        Reject([&]() { auto wrong = fifthInputs; wrong[1].LiquidType = 14;
            SerializeRawWmo(fifthRoot, wrong, true, false, true); });
        Reject([&]() { auto wrong = fifthInputs; auto mixed = fifthGroups[1]; mixed[mixed.size()-20] = 0x71;
            wrong[1].Data = mixed; SerializeRawWmo(fifthRoot, wrong, true, false, true); });
        auto namedRoot = root;
        namedRoot.GroupNames = {'a', 'n', 't', 'i', 'p', 'o', 'r', 't', 'a', 'l', 0};
        if (!ShouldSkipWmoGroup(namedRoot, details))
            throw std::runtime_error("antiportal name filtering failed");
        Reject([&]() { SerializeRawSingleWmo(root, wetGroup); });
        Reject([&]() { auto bad = wetGroup; bad[bad.size() - liquidGrid.size()] = 1;
            SerializeRawSingleWmo(root, bad, 13); });

        Bytes emptyGroup;
        Add(emptyGroup, "MVER", wmoVersion);
        Add(emptyGroup, "MOGP", Bytes(68));
        if (ReadWmoGroup(emptyGroup, &details).Triangles != 0 || details.CollisionTriangles)
            throw std::runtime_error("incorrect empty WMO group inventory");

        Reject([&]() { ReadWmoGroup(group, &details); }); // no MOPY for nonempty mesh
#ifdef FOREVER_NATIVE_G3D
        auto parent = wmoPlacement;
        parent.Scale = 1024;
        WmoEmbeddedDefinition child{234, 0, {1, 2, 3}, {0, 0, 0, 1}, 1.25f, 0};
        auto transform = ComputeEmbeddedM2Transform(parent, child);
        if (transform.Position != child.Position || transform.Rotation != std::array<float, 3>{} ||
            transform.Scale != child.Scale)
            throw std::runtime_error("incorrect embedded identity transform");
        parent.Position = {10, 20, 30};
        parent.Rotation = {0, 90, 0};
        child.Position = {1, 0, 0};
        auto rotated = ComputeEmbeddedM2Transform(parent, child);
        if (std::abs(rotated.Position[0] - 30) > 0.001f || std::abs(rotated.Position[1] - 11) > 0.001f ||
            std::abs(rotated.Position[2] - 20) > 0.001f || std::abs(rotated.Rotation[1] - 90) > 0.001f ||
            SerializeEmbeddedM2Placement(rotated, 0x80000000, 0, 32, 48, "FILE000000EA.xxx").size() != 70)
            throw std::runtime_error("incorrect native embedded rotation");
        child.Flags = 3;
        auto flagged = ComputeEmbeddedM2Transform(parent, child);
        if (flagged.Position != rotated.Position || flagged.Rotation != rotated.Rotation ||
            flagged.Scale != rotated.Scale)
            throw std::runtime_error("known embedded render flags changed collision transform");
        Reject([&]() { auto bad = child; bad.Flags = 4; ComputeEmbeddedM2Transform(parent, bad); });
        child.Flags = 0x10;
        Reject([&]() { ComputeEmbeddedM2Transform(parent, child); });
        auto modernParent = parent;
        modernParent.FileDataId = 7556033;
        if (ComputeEmbeddedM2Transform(modernParent, child).Position != rotated.Position)
            throw std::runtime_error("bounded modern sample parent transform changed");
        child.Flags = 0;
        Reject([&]() { parent.Scale = 1536; ComputeEmbeddedM2Transform(parent, child); });
#endif
        std::cout << "Modern object placement, M2, WMO fixtures and malformed geometry checks passed\n";
        std::cout << "WDT/ADT fixtures and seven malformed input cases and terrain sampling passed\n";
        return 0;
    }
    catch (std::exception const& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
