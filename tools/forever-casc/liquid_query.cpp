/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Terrain.h"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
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

void PrintMesh(ModernMesh const& mesh)
{
    if (mesh.Vertices.empty())
        throw std::runtime_error("empty modern mesh vertex list");
    std::uint64_t fingerprint = 14695981039346656037ULL;
    auto add = [&](std::uint32_t value)
    {
        for (unsigned i = 0; i < 4; ++i)
        {
            fingerprint ^= (value >> (8 * i)) & 0xff;
            fingerprint *= 1099511628211ULL;
        }
    };
    auto low = mesh.Vertices.front(), high = low;
    for (auto const& vertex : mesh.Vertices)
        for (unsigned axis = 0; axis < 3; ++axis)
        {
            low[axis] = std::min(low[axis], vertex[axis]);
            high[axis] = std::max(high[axis], vertex[axis]);
            add(std::bit_cast<std::uint32_t>(vertex[axis]));
        }
    for (auto const& face : mesh.Triangles)
    {
        for (auto i : face)
        {
            if (i >= mesh.Vertices.size())
                throw std::runtime_error("invalid modern mesh index");
            add(i);
        }
        auto const& a = mesh.Vertices[face[0]];
        auto const& b = mesh.Vertices[face[1]];
        auto const& c = mesh.Vertices[face[2]];
        double upward = (double(b[2]) - a[2]) * (double(c[0]) - a[0]) -
            (double(b[0]) - a[0]) * (double(c[2]) - a[2]);
        if (!std::isfinite(upward) || upward <= 0)
            throw std::runtime_error("invalid modern mesh winding");
    }
    std::cout << "{\"vertices\":" << mesh.Vertices.size() << ",\"triangles\":" << mesh.Triangles.size()
        << ",\"fingerprint\":" << fingerprint << ",\"min\":[" << low[0] << ',' << low[1] << ',' << low[2]
        << "],\"max\":[" << high[0] << ',' << high[1] << ',' << high[2] << "]}";
}
}

int main(int argc, char** argv)
{
    bool const modern = argc == 12 && std::string_view(argv[1]) == "--modern";
    bool const meshMode = argc == 9 && std::string_view(argv[1]) == "--mesh";
    if (modern || meshMode)
    {
        ++argv;
        --argc;
    }
    if (argc != (meshMode ? 8 : 11))
    {
        std::cerr << "Usage: forever_liquid_query [--modern] file build map tileX tileY WDT root cell column row\n"
            "       forever_liquid_query --mesh file build map tileX tileY WDT root\n";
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
        if (meshMode)
        {
            auto grid = ReadModernTerrain(bytes, build, map, tx, ty, wdt, root);
            auto mesh = BuildModernTerrainMesh(grid, tx, ty);
            std::cout << std::setprecision(17) << "{\"hole_squares\":" << mesh.HoleSquares << ",\"ground\":";
            PrintMesh(mesh.Ground);
            std::cout << ",\"liquids\":[";
            bool first = true;
            for (auto const& item : mesh.Liquids)
            {
                if (!first)
                    std::cout << ',';
                first = false;
                auto const& layer = grid.Layers.at(item.SourceIndex);
                std::cout << "{\"source\":" << item.SourceIndex << ",\"cell\":" << layer.Cell
                    << ",\"index\":" << layer.Index << ",\"type\":" << layer.Type << ",\"raw\":" << layer.Raw
                    << ",\"sound\":" << layer.SoundBank << ",\"coverage\":" << layer.Coverage << ",\"mesh\":";
                PrintMesh(item.Mesh);
                std::cout << '}';
            }
            std::cout << "],\"nav_status\":\"unavailable\"}\n";
            return 0;
        }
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
