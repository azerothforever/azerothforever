/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Terrain.h"
#include <bit>
#include <cstdint>
#include <functional>
#include <iostream>
#include <stdexcept>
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

Bytes Adt(bool duplicate = false, bool nonfinite = false)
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
        Put(height, 0, nonfinite ? 0x7FC00000 : std::bit_cast<std::uint32_t>(2.0f));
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
        std::cout << "WDT/ADT fixtures and seven malformed input cases and terrain sampling passed\n";
        return 0;
    }
    catch (std::exception const& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
