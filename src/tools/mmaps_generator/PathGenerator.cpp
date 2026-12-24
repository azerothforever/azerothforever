/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Config.h"
#include "MapBuilder.h"
#include "PathCommon.h"
#include "Timer.h"
#include "Util.h"
#include <boost/filesystem.hpp>
#ifdef FOREVER_MODERN_NAV
#include "Terrain.h"
#include <fstream>
#include <stdexcept>
#endif

using namespace MMAP;

#ifdef FOREVER_MODERN_NAV
namespace
{
void ModernRequire(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

std::vector<std::uint8_t> ReadModernFile(std::filesystem::path const& path)
{
    ModernRequire(std::filesystem::is_regular_file(path) && std::filesystem::canonical(path) == path,
        "modern experiment requires a direct regular input file");
    auto size = std::filesystem::file_size(path);
    ModernRequire(size && size <= 8 * 1024 * 1024, "modern experiment input exceeds bound");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    std::ifstream in(path, std::ios::binary);
    ModernRequire(bool(in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) &&
        in.peek() == std::char_traits<char>::eof(), "unable to read exact modern experiment input");
    return bytes;
}

MeshData PrepareModernTile(Config const& config, int map, int x, int y, bool silent, bool hasFile,
    unsigned int threads)
{
    ModernRequire(map == 1 && x == 39 && y == 33 && silent && !hasFile && threads >= 1 && threads <= 2 &&
        !config.ShouldSkipLiquid() && !config.IsDebugOutputEnabled() && config.OffMeshConnections().empty(),
        "modern experiment requires exact single tile, silent, one or two threads, liquids and no offmesh links");
    auto settings = config.GetConfigForTile(1, 39, 33);
    ModernRequire(settings.vertexPerMapEdge == 2000 && settings.vertexPerTileEdge == 80 &&
        settings.walkableRadius == 2 && settings.walkableHeight == 6 && settings.walkableClimb == 6 &&
        settings.walkableSlopeAngle == 60.0f && settings.maxSimplificationError == 1.8f &&
        settings.cellSizeHorizontal == settings.baseUnitDim && settings.cellSizeVertical == settings.baseUnitDim,
        "modern experiment requires verified default Recast settings");
    namespace fs = std::filesystem;
    auto base = fs::canonical("build-forever-casc/verification");
    auto target = base / "start-collision-1-39-33-modern-mmap";
    auto origin = base / "start-collision-1-39-33-native";
    ModernRequire(fs::canonical(config.DataDirPath()) == target && fs::canonical(target) == target &&
        !fs::exists(target / "maps") && fs::canonical(target / "mmaps") == target / "mmaps" &&
        fs::is_empty(target / "mmaps") && fs::space(target).available >= (1ULL << 30),
        "modern experiment requires exact isolated root with empty mmaps and no maps");
    ModernRequire(fs::canonical(target / "vmaps") == target / "vmaps" &&
        fs::canonical(origin / "vmaps") == origin / "vmaps",
        "modern experiment requires direct VMAP folders");
    std::size_t fileCount = 0, totalBytes = 0;
    for (auto const& entry : fs::directory_iterator(target / "vmaps"))
    {
        auto path = entry.path();
        ModernRequire(++fileCount <= 164, "unexpected modern VMAP file count");
        auto bytes = ReadModernFile(path);
        totalBytes += bytes.size();
        ModernRequire(totalBytes <= 64 * 1024 * 1024 &&
            bytes == ReadModernFile(origin / "vmaps" / path.filename()), "modern VMAP copy differs");
    }
    ModernRequire(fileCount == 164 && totalBytes == 1405905 &&
        fs::file_size(target / "vmaps/001.vmtree") == 11789 &&
        fs::file_size(target / "vmaps/001_39_33.vmtile") == 46796, "modern VMAP identity differs");
    auto bytes = ReadModernFile(target / "modern-1-39-33.mterrain");
    ModernRequire(bytes.size() == 205658 && bytes == ReadModernFile(origin / "modern-1-39-33.mterrain"),
        "modern terrain copy differs");
    auto grid = ReadModernTerrain(bytes, 71619, 1, 39, 33, 782779, 786440);
    auto mesh = BuildModernTerrainMesh(grid, 39, 33);
    ModernRequire(mesh.Ground.Vertices.size() == 37120 && mesh.Ground.Triangles.size() == 65456 &&
        mesh.HoleSquares == 20 && mesh.Liquids.size() == 114, "modern ground geometry differs");

    MeshData input;
    auto append = [](ModernMesh const& source, G3D::Array<float>& verts, G3D::Array<int>& tris)
    {
        int offset = verts.size() / 3;
        for (auto const& v : source.Vertices)
            for (float value : v)
                verts.append(value);
        for (auto const& face : source.Triangles)
            for (std::uint32_t index : face)
                tris.append(offset + static_cast<int>(index));
    };
    append(mesh.Ground, input.solidVerts, input.solidTris);
    for (auto const& layer : mesh.Liquids)
    {
        auto const& source = grid.Layers.at(layer.SourceIndex);
        ModernRequire((source.Type == 1240 || source.Type == 1250) && source.SoundBank == 0,
            "unverified modern liquid classification");
        append(layer.Mesh, input.liquidVerts, input.liquidTris);
        for (std::size_t i = 0; i < layer.Mesh.Triangles.size(); ++i)
            input.liquidType.append(NAV_WATER);
    }
    ModernRequire(input.liquidVerts.size() == 9234 * 3 && input.liquidTris.size() == 11184 * 3 &&
        input.liquidType.size() == 11184, "modern liquid geometry differs");
    // Load the already verified native VMAP before starting a builder worker.
    TerrainBuilder loader(target.string(), false);
    ModernRequire(loader.loadVMap(1, 33, 39, input) && input.solidTris.size() > 65456 * 3 &&
        input.liquidVerts.size() == 9234 * 3 && input.liquidTris.size() == 11184 * 3 &&
        input.liquidType.size() == 11184, "modern dry VMAP input differs");
    printf("modern_mesh_preloaded ground_triangles=65456 liquid_triangles=11184 combined_solid_triangles=%d\n",
        input.solidTris.size() / 3);
    return input;
}
}
#endif

bool checkDirectories(std::string const& dataDirPath, bool debugOutput)
{
    std::vector<std::string> dirFiles;

    if (getDirContents(dirFiles, (std::filesystem::path(dataDirPath) / "maps").string()) == LISTFILE_DIRECTORY_NOT_FOUND || dirFiles.empty())
    {
        printf("'maps' directory is empty or does not exist\n");
        return false;
    }

    dirFiles.clear();
    if (getDirContents(dirFiles, (std::filesystem::path(dataDirPath) / "vmaps").string(), "*.vmtree") == LISTFILE_DIRECTORY_NOT_FOUND || dirFiles.empty())
    {
        printf("'vmaps' directory is empty or does not exist\n");
        return false;
    }

    dirFiles.clear();
    if (getDirContents(dirFiles, (std::filesystem::path(dataDirPath) / "mmaps").string()) == LISTFILE_DIRECTORY_NOT_FOUND)
    {
        return boost::filesystem::create_directory((std::filesystem::path(dataDirPath) / "mmaps").string());
    }

    dirFiles.clear();
    if (debugOutput && getDirContents(dirFiles, (std::filesystem::path(dataDirPath) / "meshes").string()) == LISTFILE_DIRECTORY_NOT_FOUND)
    {
        printf("'meshes' directory does not exist creating...\n");
        return boost::filesystem::create_directory((std::filesystem::path(dataDirPath) / "meshes").string());
    }

    return true;
}

bool handleArgs(int argc, char** argv,
                int& mapnum,
                int& tileX,
                int& tileY,
                std::string& configFilePath,
                bool& silent,
                bool& modern,
                char*& file,
                unsigned int& threads)
{
    bool hasCustomConfigPath = false;
    char* param = nullptr;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--config") == 0)
        {
            param = argv[++i];
            if (!param)
                return false;

            hasCustomConfigPath = true;
            configFilePath = param;
        }
        else if (strcmp(argv[i], "--threads") == 0)
        {
            param = argv[++i];
            if (!param)
                return false;
            threads = static_cast<unsigned int>(std::max(0, atoi(param)));
        }
        else if (strcmp(argv[i], "--file") == 0)
        {
            param = argv[++i];
            if (!param)
                return false;
            file = param;
        }
        else if (strcmp(argv[i], "--tile") == 0)
        {
            param = argv[++i];
            if (!param)
                return false;

            char* stileX = strtok(param, ",");
            char* stileY = strtok(nullptr, ",");
            int tilex = atoi(stileX);
            int tiley = atoi(stileY);

            if ((tilex > 0 && tilex < 64) || (tilex == 0 && strcmp(stileX, "0") == 0))
                tileX = tilex;
            if ((tiley > 0 && tiley < 64) || (tiley == 0 && strcmp(stileY, "0") == 0))
                tileY = tiley;

            if (tileX < 0 || tileY < 0)
            {
                printf("invalid tile coords.\n");
                return false;
            }
        }
        else if (strcmp(argv[i], "--modern-terrain") == 0)
        {
#ifdef FOREVER_MODERN_NAV
            modern = true;
#else
            printf("modern terrain requires opt-in CASC tools\n");
            return false;
#endif
        }
        else if (strcmp(argv[i], "--silent") == 0)
        {
            silent = true;
        }
        else
        {
            int map = atoi(argv[i]);
            if (map > 0 || (map == 0 && (strcmp(argv[i], "0") == 0)))
                mapnum = map;
            else
            {
                printf("invalid map id\n");
                return false;
            }
        }
    }

    if (!hasCustomConfigPath)
    {
        FILE* f = fopen(configFilePath.c_str(), "r");
        if (!f)
        {
            auto execRelPath = std::filesystem::path(executableDirectoryPath())/configFilePath;
            f = fopen(execRelPath.string().c_str(), "r");
            if (!f)
            {
                printf("Failed to load configuration. Ensure that 'mmaps-config.yaml' exists in the current directory or specify its path using the --config option.'\n");
                return false;
            }
            configFilePath = execRelPath.string();
        }
        fclose(f);
    }

    return true;
}

int finish(char const* message, int returnValue)
{
    printf("%s", message);
    getchar(); // Wait for user input
    return returnValue;
}

int main(int argc, char** argv)
{
    unsigned int threads = std::thread::hardware_concurrency();
    int mapnum = -1;
    int tileX = -1, tileY = -1;
    bool silent = false, modern = false;
    char* file = nullptr;
    std::string configFilePath = "mmaps-config.yaml";
    bool validParam = handleArgs(argc, argv, mapnum,
                                 tileX, tileY, configFilePath, silent, modern, file, threads);

    if (!validParam)
        return silent ? -1 : finish("You have specified invalid parameters", -1);

    auto config = Config::FromFile(configFilePath);
    if (!config)
        return silent ? -1 : finish("Failed to load configuration. Ensure that 'mmaps-config.yaml' exists in the current directory or specify its path using the --config option.", -1);

    if (mapnum == -1 && config->IsDebugOutputEnabled())
    {
        if (silent)
            return -2;

        printf("You have specified debug output, but didn't specify a map to generate.\n");
        printf("This will generate debug output for ALL maps.\n");
        printf("Are you sure you want to continue? (y/n) ");
        if (getchar() != 'y')
            return 0;
    }

#ifdef FOREVER_MODERN_NAV
    if (modern)
    {
        try
        {
            auto input = PrepareModernTile(*config, mapnum, tileX, tileY, silent, file != nullptr, threads);
            MapBuilder builder(&config.value(), mapnum, threads);
            builder.buildSingleTile(mapnum, tileX, tileY, &input);
            auto output = std::filesystem::path(config->MMapsPath());
            ModernRequire(std::filesystem::is_regular_file(output / "001.mmap") &&
                std::filesystem::is_regular_file(output / "0013339.mmtile") &&
                std::filesystem::file_size(output / "001.mmap") == 28 &&
                std::filesystem::file_size(output / "0013339.mmtile") > 0,
                "modern experiment did not generate exact mmap files");
            printf("modern_mmap_experiment_generated=true not_entry_authorization=true\n");
            return 0;
        }
        catch (std::exception const& error)
        {
            printf("modern terrain rejected: %s\n", error.what());
            return -3;
        }
    }
#endif
    if (!checkDirectories(config->DataDirPath(), config->IsDebugOutputEnabled()))
        return silent ? -3 : finish("Press ENTER to close...", -3);

    MapBuilder builder(&config.value(), mapnum, threads);

    uint32 start = getMSTime();
    if (file)
        builder.buildMeshFromFile(file);
    else if (tileX > -1 && tileY > -1 && mapnum >= 0)
        builder.buildSingleTile(mapnum, tileX, tileY);
    else if (mapnum >= 0)
        builder.buildMaps(uint32(mapnum));
    else
        builder.buildMaps({});

    if (!silent)
        printf("Finished. MMAPS were built in %s\n", secsToTimeString(GetMSTimeDiffToNow(start) / 1000).c_str());
    return 0;
}
