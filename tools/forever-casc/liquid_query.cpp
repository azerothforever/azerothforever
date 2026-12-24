/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Terrain.h"
#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
template<class T>
T Parse(std::string_view text)
{
    T value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        throw std::runtime_error("invalid query argument");

    return value;
}

template<class T>
void Array(std::array<T, 4> const& values)
{
    std::cout << '[' << +values[0] << ',' << +values[1] << ',' << +values[2] << ',' << +values[3] << ']';
}
}

int main(int argc, char** argv)
{
    bool const modern = argc == 12 && std::string_view(argv[1]) == "--modern";
    if (modern)
    {
        ++argv;
        --argc;
    }
    if (argc != 11)
    {
        std::cerr << "Usage: forever_liquid_query [--modern] file build map tileX tileY WDT root cell column row\n";
        return 2;
    }
    try
    {
        std::ifstream in(argv[1], std::ios::binary | std::ios::ate);
        auto size = in.tellg();
        if (!in || size < 32 || size > 8 * 1024 * 1024)
            throw std::runtime_error("invalid sidecar file size");

        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
        in.seekg(0);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
            in.peek() != std::char_traits<char>::eof())
            throw std::runtime_error("unable to read exact sidecar bytes");

        auto build = Parse<std::uint32_t>(argv[2]), map = Parse<std::uint32_t>(argv[3]);
        auto tx = Parse<std::uint16_t>(argv[4]), ty = Parse<std::uint16_t>(argv[5]);
        auto wdt = Parse<std::uint32_t>(argv[6]), root = Parse<std::uint32_t>(argv[7]);
        auto cell = Parse<std::uint16_t>(argv[8]);
        double column = Parse<double>(argv[9]), row = Parse<double>(argv[10]);
        std::vector<LiquidSquareSample> samples;
        std::cout << std::setprecision(17);
        if (modern)
        {
            auto grid = ReadModernTerrain(bytes, build, map, tx, ty, wdt, root);
            samples = QueryLiquidLayers(grid.Layers, cell, column, row);
            TerrainSamplePoint point{ static_cast<float>((cell / 16) * 8 + row),
                static_cast<float>((cell % 16) * 8 + column) };
            if (static_cast<unsigned>(point.Row) / 8 != cell / 16 ||
                static_cast<unsigned>(point.Column) / 8 != cell % 16 ||
                static_cast<unsigned>(point.Row) % 8 != static_cast<unsigned>(row) ||
                static_cast<unsigned>(point.Column) % 8 != static_cast<unsigned>(column))
                throw std::runtime_error("modern terrain query crosses a float32 cell boundary");
            auto terrain = SampleModernTerrain(grid, point);
            std::cout << "{\"terrain\":{\"height\":" << terrain.Height << ",\"area\":" << terrain.AreaId
                << ",\"hole\":" << terrain.Hole << "},\"layers\":";
        }
        else
        {
            auto layers = ReadLiquidLayers(bytes, build, map, tx, ty, wdt, root);
            samples = QueryLiquidLayers(layers, cell, column, row);
        }
        std::cout << '[';
        bool first = true;
        for (auto const& sample : samples)
        {
            if (!first)
                std::cout << ',';

            first = false;
            std::cout << "{\"index\":" << sample.Index << ",\"type\":" << sample.Type << ",\"raw\":" << sample.Raw
                << ",\"sound\":" << sample.SoundBank << ",\"attributes\":" << sample.HasAttributes
                << ",\"fishable\":" << sample.Fishable << ",\"deep\":" << sample.Deep << ",\"heights\":";
            Array(sample.Heights);
            std::cout << ",\"depth\":";
            Array(sample.Depth);
            std::cout << ",\"candidate_height\":" << sample.CandidateHeight << '}';
        }
        std::cout << (modern ? "]}\n" : "]\n");
    }
    catch (std::exception const& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
