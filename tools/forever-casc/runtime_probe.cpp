/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "Config.h"
#include "GridTerrainData.h"
#include "MMapMgr.h"
#include "MapDefines.h"
#include "MapTree.h"
#include "ModelIgnoreFlags.h"
#include "ModelInstance.h"
#include "Terrain.h"
#include "VMapDefinitions.h"
#include "VMapMgr2.h"
#include "WorldModel.h"
#include <DetourCommon.h>
#include <DetourNavMeshQuery.h>
#include <G3D/Matrix3.h>
#include <G3D/Ray.h>
#include <G3D/Vector3.h>
#include <G3D/g3dmath.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
void Require(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

void CheckSurfaceSamples(char** argv)
{
    auto parse = [](std::string_view text)
    {
        uint32 value = 0;
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        Require(error == std::errc{} && end == text.data() + text.size(), "invalid sample identity");
        return value;
    };
    uint32 map = parse(argv[2]), tx = parse(argv[3]), ty = parse(argv[4]), wdt = parse(argv[5]), root = parse(argv[6]);
    Require(tx < 64 && ty < 64 && wdt && root, "invalid sample tile identity");
    auto points = ReadTerrainWorldSamples(std::cin, tx, ty);
    namespace fs = std::filesystem;
    auto base = fs::canonical("build-forever-casc/verification");
    fs::path path;
    bool modern = false;
    if (map == 0 && tx == 32 && ty == 48 && wdt == 775971 && root == 778027)
        path = base / "maps/0004832.map";
    else if (map == 1 && tx == 32 && ty == 37 && wdt == 782779 && root == 784900)
        path = base / "start-maps-1-32-37/0013732.map";
    else if (map == 0 && tx == 31 && ty == 43 && wdt == 775971 && root == 777802)
        path = base / "start-maps-0-31-43/0004331.map";
    else if ((map == 1 && tx == 39 && ty == 33) || (map == 1 && tx == 30 && ty == 12) ||
        (map == 0 && tx == 28 && ty == 28))
    {
        modern = true;
        path = base / ("modern-" + std::to_string(map) + "-" + std::to_string(tx) + "-" +
            std::to_string(ty) + ".mterrain");
    }
    Require(!path.empty() && fs::is_regular_file(path) && !fs::is_symlink(fs::symlink_status(path)) &&
        fs::canonical(path) == path && fs::file_size(path) > 0 && fs::file_size(path) <= 8 * 1024 * 1024,
        "unsafe or unsupported native sample file");
    GridTerrainData terrain;
    std::optional<ModernTerrainGrid> grid;
    if (modern)
    {
        std::ifstream stream(path, std::ios::binary);
        std::vector<uint8> bytes(static_cast<std::size_t>(fs::file_size(path)));
        Require(bool(stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) &&
            stream.peek() == std::char_traits<char>::eof(), "native surface read failed");
        grid = ReadModernTerrain(bytes, 71619, map, tx, ty, wdt, root);
    }
    else
        Require(terrain.Load(path.string()) == TerrainMapDataReadResult::Success, "native MAPS sample load failed");

    std::cout << "native_surface_samples=true build=71619 map=" << map << " tile_x=" << tx
        << " tile_y=" << ty << " wdt=" << wdt << " root=" << root << " count=" << points.size() << '\n';
    for (auto const& xy : points)
    {
        TerrainSample sample;
        if (grid)
            sample = SampleModernTerrain(*grid, xy.Local);
        else
        {
            float height = terrain.getHeight(xy.X, xy.Y);
            sample = {height, terrain.getArea(xy.X, xy.Y), height == INVALID_HEIGHT};
        }
        Require(std::isfinite(sample.Height), "nonfinite native surface height");
        std::cout << "surface_xy=" << xy.X << ',' << xy.Y << " height=" << sample.Height
            << " area=" << sample.AreaId << " hole=" << sample.Hole << '\n';
    }
}

void CheckStaticSamples(char** argv)
{
    auto integer = [](std::string_view text)
    {
        uint32 value = 0;
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        Require(error == std::errc{} && end == text.data() + text.size(), "invalid static sample identity");
        return value;
    };
    auto real = [](std::string_view text)
    {
        float value = 0;
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        Require(error == std::errc{} && end == text.data() + text.size() && std::isfinite(value),
            "invalid static sample coordinate");
        return value;
    };
    uint32 map = integer(argv[2]), tx = integer(argv[3]), ty = integer(argv[4]),
        wdt = integer(argv[5]), root = integer(argv[6]);
    std::array<float, 3> start{real(argv[7]), real(argv[8]), real(argv[9])};
    float orientation = real(argv[10]);
    Require(orientation >= 0 && orientation <= 6.283187f, "invalid static origin orientation");
    auto points = ReadLocalStaticSamples(std::cin, tx, ty, start);
    struct Tile
    {
        uint32 Map, X, Y, Wdt, Root, Instances, Files;
        char const* Directory;
    };
    constexpr Tile tiles[] =
    {
        {0, 32, 48, 775971, 778027, 4469, 232, "mmap-tile-0-32-48"},
        {1, 32, 37, 782779, 784900, 315, 90, "start-collision-1-32-37-native"},
        {0, 31, 43, 775971, 777802, 985, 131, "start-collision-0-31-43-native"},
        {1, 39, 33, 782779, 786440, 544, 164, "start-collision-1-39-33-modern-mmap"},
        {1, 30, 12, 782779, 784305, 617, 97, "start-collision-1-30-12-modern-mmap"},
        {0, 28, 28, 775971, 777127, 479, 66, "start-collision-0-28-28-modern-mmap"},
    };
    auto tile = std::find_if(std::begin(tiles), std::end(tiles), [&](Tile const& t)
        { return t.Map == map && t.X == tx && t.Y == ty && t.Wdt == wdt && t.Root == root; });
    Require(tile != std::end(tiles), "unsupported static sample tile identity");
    namespace fs = std::filesystem;
    auto path = fs::canonical("build-forever-casc/verification") / tile->Directory / "vmaps";
    Require(fs::canonical(path) == path && !fs::is_symlink(fs::symlink_status(path)), "unsafe static tile path");
    std::size_t count = 0, bytes = 0;
    for (auto const& file : fs::directory_iterator(path))
    {
        Require(file.is_regular_file() && !file.is_symlink() &&
            fs::canonical(file.path()) == file.path() && file.file_size() > 0 &&
            file.file_size() <= 128 * 1024 * 1024, "unsafe static tile asset");
        bytes += file.file_size();
        Require(++count <= tile->Files && bytes <= 128 * 1024 * 1024, "static tile inventory exceeds bound");
    }
    Require(count == tile->Files, "static tile file count differs");
    VMAP::StaticMapTree tree(map, path.string());
    Require(tree.InitMap(VMAP::VMapMgr2::getMapFileName(map)) && tree.LoadMapTile(ty, tx) &&
        tree.isTiled() && tree.numLoadedTiles() == 1, "static tile unavailable");
    VMAP::ModelInstance* models = nullptr;
    uint32 instances = 0;
    tree.GetModelInstances(models, instances);
    Require(models && instances == tile->Instances, "static tile instance count differs");
    auto eye = VMAP::VMapMgr2::convertPositionToInternalRep(start[0], start[1], start[2] + 1.5f);
    std::cout << "static_samples=true build=71619 map=" << map << " tile_x=" << tx << " tile_y=" << ty
        << " wdt=" << wdt << " root=" << root << " instances=" << instances
        << " start=" << start[0] << ',' << start[1] << ',' << start[2] << ',' << orientation
        << " count=" << points.size() << '\n';
    for (auto const& p : points)
    {
        auto at = [&](float dz) { return VMAP::VMapMgr2::convertPositionToInternalRep(p[0], p[1], p[2] + dz); };
        auto origin = at(0.5f);
        float floor = tree.getHeight(origin, 2.5f);
        bool floorHit = std::isfinite(floor);
        Require(floorHit ? floor >= p[2] - 2.001f && floor <= p[2] + 0.501f :
            std::isinf(floor) && floor > 0, "invalid static floor result");
        G3D::Vector3 ceiling;
        bool up = tree.GetObjectHitPos(origin, at(10.f), ceiling, 0.f);
        Require(!up || (std::isfinite(ceiling.z) && ceiling.z >= p[2] + 0.499f && ceiling.z <= p[2] + 10.001f),
            "invalid static ceiling result");
        VMAP::LocationInfo location;
        bool located = tree.GetLocationInfo(origin, location);
        Require(!located || (location.hitInstance && location.hitModel && std::isfinite(location.ground_Z)),
            "invalid static WMO location");
        bool vertical = tree.isInLineOfSight(origin, at(2.f), VMAP::ModelIgnoreFlags::Nothing);
        bool los = tree.isInLineOfSight(eye, at(1.5f), VMAP::ModelIgnoreFlags::Nothing);
        std::cout << "static_xyz=" << p[0] << ',' << p[1] << ',' << p[2] << " floor=";
        if (floorHit)
            std::cout << floor;
        else
            std::cout << "none";
        std::cout << " ceiling=";
        if (up)
            std::cout << ceiling.z;
        else
            std::cout << "none";
        std::cout << " location=";
        if (located)
            std::cout << location.hitInstance->ID << ',' << location.rootId << ','
                << location.hitModel->GetWmoID() << ',' << location.ground_Z;
        else
            std::cout << "none";
        std::cout << " vertical_los=" << vertical << " start_los=" << los << '\n';
    }
    tree.UnloadMapTile(ty, tx);
    tree.UnloadMap();
}

void CheckMapOnly(char** argv)
{
    GridTerrainData terrain;
    Require(terrain.Load(argv[2]) == TerrainMapDataReadResult::Success, "native MAPS grid load failed");
    float x = std::stof(argv[3]), y = std::stof(argv[4]), expected = std::stof(argv[5]);
    unsigned long area = std::stoul(argv[6]);
    std::string holeArg = argv[7];
    Require(std::isfinite(x) && std::isfinite(y) && std::isfinite(expected) &&
        area <= 65535 && (holeArg == "0" || holeArg == "1"), "invalid native map sample");
    float height = terrain.getHeight(x, y);
    uint16 actualArea = terrain.getArea(x, y);
    Require(actualArea == area && (holeArg == "1" ? height == INVALID_HEIGHT :
        std::isfinite(height) && height != INVALID_HEIGHT && std::abs(height - expected) < 0.05f),
        "native terrain sample differs");
    std::cout << "native_map_only=true height=" << height << " area=" << actualArea << '\n';
}

void CheckTerrain(std::string const& path)
{
    GridTerrainData terrain;
    Require(terrain.Load(path) == TerrainMapDataReadResult::Success, "native MAPS grid load failed");
    float spawn = terrain.getHeight(-8949.95f, -132.493f);
    uint16 area = terrain.getArea(-8949.95f, -132.493f);
    float hole = terrain.getHeight(-8659.37495f, -117.70833f);
    float wetTerrain = terrain.getHeight(-8534.37495f, -459.375f);
    float water = terrain.getLiquidLevel(-8534.37495f, -459.375f);
    uint16 wetArea = terrain.getArea(-8534.37495f, -459.375f);
    std::cout << "terrain_loaded=true spawn_height=" << spawn << " spawn_area=" << area
        << " hole_height=" << hole << " wet_terrain=" << wetTerrain << " wet_area=" << wetArea
        << " water_height=" << water << '\n';
    Require(std::abs(spawn - 83.5309f) < 0.02f && area == 9, "native spawn terrain differs");
    Require(hole == INVALID_HEIGHT, "native hole query differs");
    Require(std::abs(wetTerrain - 142.366f) < 0.02f && std::abs(water - 143.96016f) < 0.02f && wetArea == 12,
        "native terrain liquid query differs");
}

void CheckCollision(VMAP::StaticMapTree& tree, VMAP::ModelInstance& instance)
{
    using G3D::Vector3;
    Vector3 center = (instance.iBound.low() + instance.iBound.high()) * 0.5f;
    Vector3 from(center.x, center.y, instance.iBound.high().z + 1.0f);
    float distance = from.z - instance.iBound.low().z + 1.0f;
    G3D::Ray ray(from, Vector3(0, 0, -1));
    Require(instance.intersectRay(ray, distance, false, VMAP::ModelIgnoreFlags::Nothing),
        "real embedded model center ray missed");
    float expected = from.z - distance;
    Vector3 nearTop(center.x, center.y, expected + 0.1f);
    Vector3 nearBottom(center.x, center.y, expected - 0.1f);
    float height = tree.getHeight(nearTop, 0.2f);
    Vector3 hit;
    bool hitResult = tree.GetObjectHitPos(nearTop, nearBottom, hit, 0.0f);
    bool los = tree.isInLineOfSight(nearTop, nearBottom, VMAP::ModelIgnoreFlags::Nothing);
    auto world = VMAP::VMapMgr2::convertPositionToInternalRep(center.x, center.y, height);
    std::cout << "native_model_query_id=" << instance.ID << " name=" << instance.name
        << " world_x=" << world.x << " world_y=" << world.y << " model_height=" << expected
        << " tree_height=" << height << " hit_z=" << hit.z << " hit=" << hitResult << " los=" << los << '\n';
    Require(std::isfinite(height) && std::abs(height - expected) < 0.05f && hitResult &&
        std::abs(hit.z - height) < 0.05f && !los, "native tree collision query differs");
}

void CheckWmoLiquid(VMAP::ModelInstance& instance)
{
    using G3D::Vector3;
    std::vector<VMAP::GroupModel> groups;
    instance.getWorldModel()->GetGroupModels(groups);
    auto group = std::find_if(groups.begin(), groups.end(), [](auto const& g)
        { return g.GetWmoID() == 84813 && g.GetLiquidType() == 13; });
    Require(group != groups.end(), "native WMO liquid group not found");
    std::vector<Vector3> vertices;
    std::vector<VMAP::MeshTriangle> triangles;
    VMAP::WmoLiquid* liquid = nullptr;
    group->GetMeshData(vertices, triangles, liquid);
    Require(liquid, "native liquid pointer absent");
    uint32 width = 0, height = 0;
    Vector3 corner;
    liquid->GetPosInfo(width, height, corner);
    Require(width == 5 && height == 5 && (liquid->GetFlagsStorage()[0] & 0xF) != 0xF, "unexpected wet grid");
    Vector3 local(corner.x + LIQUID_TILE_SIZE * 0.25f, corner.y + LIQUID_TILE_SIZE * 0.25f, corner.z);
    float localHeight = 0;
    Require(group->GetLiquidLevel(local, localHeight) && std::abs(localHeight + 7.636057f) < 0.001f,
        "native group liquid query differs");
    G3D::Matrix3 rotation = G3D::Matrix3::fromEulerAnglesZYX(G3D::toRadians(instance.iRot.y),
        G3D::toRadians(instance.iRot.x), G3D::toRadians(instance.iRot.z));
    Vector3 internal = instance.iPos + rotation * (local * instance.iScale);
    VMAP::LocationInfo location;
    location.hitModel = &*group;
    float transformed = 0;
    Require(instance.GetLiquidLevel(internal, location, transformed), "native WMO transformed liquid query failed");
    local.z = localHeight;
    float expected = (instance.iPos + rotation * (local * instance.iScale)).z;
    Require(std::abs(transformed - expected) < 0.001f, "native WMO liquid transform differs");
    auto world = VMAP::VMapMgr2::convertPositionToInternalRep(internal.x, internal.y, transformed);
    std::cout << "native_wmo_liquid_id=" << instance.ID << " group=" << group->GetWmoID()
        << " liquid_type=" << group->GetLiquidType() << " local_height=" << localHeight
        << " world_x=" << world.x << " world_y=" << world.y << " world_height=" << transformed << '\n';
}

void CheckVmap(std::string const& path)
{
    VMAP::VMapMgr2 manager;
    Require(manager.existsMap(path.c_str(), 0, 48, 32) == VMAP::LoadResult::Success, "native VMAP file check failed");
    VMAP::StaticMapTree tree(0, path);
    Require(tree.InitMap(VMAP::VMapMgr2::getMapFileName(0)), "native tree init failed");
    Require(tree.LoadMapTile(48, 32), "native tile load failed");
    VMAP::ModelInstance* models = nullptr;
    uint32 count = 0;
    tree.GetModelInstances(models, count);
    Require(models && count == 4469 && tree.isTiled() && tree.numLoadedTiles() == 1, "native tile count differs");
    std::size_t wmos = 0;
    VMAP::ModelInstance* collision = nullptr;
    VMAP::ModelInstance* liquid = nullptr;
    for (uint32 i = 0; i < count; ++i)
    {
        auto& model = models[i];
        Require(model.getWorldModel() != nullptr, "native instance missing WorldModel");
        wmos += !(model.flags & VMAP::MOD_M2);
        if (model.ID == 2147487433U && model.name == "FILE00030C8F.xxx")
            collision = &model;
        if (model.ID == 10047 && model.name == "FILE00797FCE.xxx")
            liquid = &model;
    }
    std::cout << "vmap_loaded=true native_grid=48,32 instances=" << count << " wmos=" << wmos << '\n';
    Require(wmos == 8 && collision && liquid, "native sample instances missing");
    CheckCollision(tree, *collision);
    CheckWmoLiquid(*liquid);
    tree.UnloadMapTile(48, 32);
    tree.UnloadMap();
    Require(tree.numLoadedTiles() == 0, "native tile did not unload");
}

void CheckMmap(std::string const& mapPath, std::string const& dataPath)
{
    GridTerrainData terrain;
    Require(terrain.Load(mapPath) == TerrainMapDataReadResult::Success, "native MAPS reload failed");
    std::filesystem::current_path(dataPath);
    sConfigMgr->Configure("mmap-probe.conf", {});
    Require(sConfigMgr->LoadAppConfigs(), "native MMAP probe config load failed");
    auto mesh = MMAP::MMapMgr::LoadNavMesh(0);
    Require(mesh && MMAP::MMapMgr::LoadTile(mesh.get(), 0, 48, 32), "native MMAP load failed");
    auto query = MMAP::MMapMgr::CreateNavMeshQuery(mesh.get());
    Require(query != nullptr, "native Detour query init failed");
    int tiles = 0, polygons = 0, ground = 0;
    dtNavMesh const& loaded = *mesh;
    for (int i = 0; i < loaded.getMaxTiles(); ++i)
    {
        auto const* tile = loaded.getTile(i);
        if (!tile || !tile->header)
            continue;
        ++tiles;
        polygons += tile->header->polyCount;
        for (int j = 0; j < tile->header->polyCount; ++j)
            ground += (tile->polys[j].flags & NAV_GROUND) != 0;
    }
    std::cout << "mmap_tiles=" << tiles << " polygons=" << polygons << " ground=" << ground << '\n';
    Require(tiles == 1 && polygons > 0 && ground > 0, "native MMAP contains no ground mesh");

    constexpr float x1 = -8949.95f, y1 = -132.493f, x2 = -8941.95f, y2 = -127.493f;
    float start[] = { y1, terrain.getHeight(x1, y1), x1 };
    float end[] = { y2, terrain.getHeight(x2, y2), x2 };
    float extents[] = { 3.0f, 5.0f, 3.0f };
    float nearestStart[3], nearestEnd[3];
    dtQueryFilter filter;
    filter.setIncludeFlags(NAV_GROUND);
    dtPolyRef startRef = 0, endRef = 0;
    Require(dtStatusSucceed(query->findNearestPoly(start, extents, &filter, &startRef, nearestStart)) && startRef,
        "start ground polygon not found");
    Require(dtStatusSucceed(query->findNearestPoly(end, extents, &filter, &endRef, nearestEnd)) && endRef,
        "end ground polygon not found");
    Require(dtVdist(start, nearestStart) <= 5.0f && dtVdist(end, nearestEnd) <= 5.0f,
        "ground projection too far from terrain");
    std::array<dtPolyRef, 256> path{};
    int count = 0;
    dtStatus status = query->findPath(startRef, endRef, nearestStart, nearestEnd, &filter,
        path.data(), &count, static_cast<int>(path.size()));
    Require(dtStatusSucceed(status) && !dtStatusDetail(status, DT_PARTIAL_RESULT | DT_BUFFER_TOO_SMALL) &&
        count > 0 && path[0] == startRef && path[count - 1] == endRef, "native ground path did not reach destination");
    std::array<float, 256 * 3> straight{};
    std::array<unsigned char, 256> flags{};
    int points = 0;
    status = query->findStraightPath(nearestStart, nearestEnd, path.data(), count, straight.data(),
        flags.data(), nullptr, &points, static_cast<int>(flags.size()));
    Require(dtStatusSucceed(status) && !dtStatusDetail(status, DT_BUFFER_TOO_SMALL) && points >= 2 &&
        (flags[0] & DT_STRAIGHTPATH_START) && (flags[points - 1] & DT_STRAIGHTPATH_END) &&
        dtVdist(straight.data(), nearestStart) < 0.01f &&
        dtVdist(straight.data() + (points - 1) * 3, nearestEnd) < 0.01f, "native straight path incomplete");
    std::cout << "native_mmap_path=true polygons=" << count << " points=" << points
        << " start_world=" << nearestStart[2] << ',' << nearestStart[0] << ',' << nearestStart[1]
        << " end_world=" << nearestEnd[2] << ',' << nearestEnd[0] << ',' << nearestEnd[1] << '\n';
}

void CheckLocalMovePath(char** argv)
{
    auto integer = [](std::string_view text)
    {
        uint32 value{};
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        Require(error == std::errc{} && end == text.data() + text.size(), "invalid local path identity");
        return value;
    };
    auto real = [](std::string_view text)
    {
        float value{};
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        Require(error == std::errc{} && end == text.data() + text.size() && std::isfinite(value),
            "invalid local path coordinate");
        return value;
    };
    uint32 map = integer(argv[2]), tx = integer(argv[3]), ty = integer(argv[4]);
    uint32 wdt = integer(argv[5]), root = integer(argv[6]);
    std::array<float, 3> start{real(argv[7]), real(argv[8]), real(argv[9])};
    std::array<float, 3> end{real(argv[10]), real(argv[11]), real(argv[12])};
    auto within = [&](std::array<float, 3> const& p)
    {
        return std::all_of(p.begin(), p.end(), [](float f) { return std::isfinite(f); }) &&
            std::abs(p[2]) <= 20000.0f && std::floor(32.0 - double(p[1]) / 533.33333) == tx &&
            std::floor(32.0 - double(p[0]) / 533.33333) == ty;
    };
    double horizontal = std::hypot(double(start[0]) - end[0], double(start[1]) - end[1]);
    Require(within(start) && within(end) && horizontal > 0 && horizontal <= 5 &&
        std::abs(double(start[2]) - end[2]) <= 2, "local path outside bounded tile");
    struct Tile
    {
        uint32 Map, X, Y, Wdt, Root, Polygons;
        char const* Directory;
        char const* Mmap;
        char const* Mmtile;
    };
    constexpr Tile tiles[] = {
        {0, 32, 48, 775971, 778027, 5442, "mmap-tile-0-32-48", "000.mmap", "0004832.mmtile"},
        {1, 32, 37, 782779, 784900, 2444, "start-collision-1-32-37-native", "001.mmap", "0013732.mmtile"},
        {0, 31, 43, 775971, 777802, 4504, "start-collision-0-31-43-native", "000.mmap", "0004331.mmtile"},
        {1, 39, 33, 782779, 786440, 5990, "start-collision-1-39-33-modern-mmap", "001.mmap", "0013339.mmtile"},
        {1, 30, 12, 782779, 784305, 5671, "start-collision-1-30-12-modern-mmap", "001.mmap", "0011230.mmtile"},
        {0, 28, 28, 775971, 777127, 4938, "start-collision-0-28-28-modern-mmap", "000.mmap", "0002828.mmtile"}};
    auto tile = std::find_if(std::begin(tiles), std::end(tiles), [&](Tile const& t)
        { return map == t.Map && tx == t.X && ty == t.Y && wdt == t.Wdt && root == t.Root; });
    Require(tile != std::end(tiles), "unsupported local path tile identity");
    if (map == 0 && tx == 28 && ty == 28)
        Require(start == std::array<float, 3>{1676.7099609375f, 1678.31005859375f, 121.66999816894531f} &&
            end[0] == start[0] - 4.0f && end[1] == start[1] + 3.0f &&
            std::abs(end[2] - 120.718853f) < .01f, "unsupported underground local path");
    namespace fs = std::filesystem;
    auto directory = fs::canonical("build-forever-casc/verification") / tile->Directory;
    auto safeFile = [](fs::path const& path, std::uintmax_t max)
    {
        return fs::is_regular_file(path) && !fs::is_symlink(fs::symlink_status(path)) &&
            fs::canonical(path) == path && fs::file_size(path) > 0 && fs::file_size(path) <= max;
    };
    Require(fs::canonical(directory) == directory && fs::canonical(directory / "mmaps") == directory / "mmaps" &&
        safeFile(directory / "mmaps" / tile->Mmap, 128) &&
        safeFile(directory / "mmaps" / tile->Mmtile, 64 * 1024 * 1024) &&
        safeFile(directory / "mmap-probe.conf", 128), "unsafe local navigation artifact");
    std::size_t countFiles = 0;
    for (auto const& file : fs::directory_iterator(directory / "mmaps"))
    {
        Require(file.path().filename() == tile->Mmap || file.path().filename() == tile->Mmtile,
            "unexpected local navigation file");
        ++countFiles;
    }
    Require(countFiles == 2, "local navigation inventory differs");
    std::ifstream config(directory / "mmap-probe.conf");
    std::string line, dirLine, tail;
    Require(bool(std::getline(config, line)) && line == "[worldserver]" &&
        bool(std::getline(config, dirLine)) && dirLine == "DataDir = \".\"" &&
        !std::getline(config, tail), "unexpected local navigation config");

    fs::current_path(directory);
    sConfigMgr->Configure("mmap-probe.conf", {});
    Require(sConfigMgr->LoadAppConfigs(), "local navigation configuration unavailable");
    auto mesh = MMAP::MMapMgr::LoadNavMesh(map);
    Require(mesh && MMAP::MMapMgr::LoadTile(mesh.get(), map, ty, tx), "local navigation tile unavailable");
    auto query = MMAP::MMapMgr::CreateNavMeshQuery(mesh.get());
    Require(query != nullptr, "local navigation query unavailable");
    unsigned loadedTiles = 0, polygons = 0;
    dtNavMesh const& loaded = *mesh;
    for (int i = 0; i < loaded.getMaxTiles(); ++i)
    {
        auto const* mt = loaded.getTile(i);
        if (mt && mt->header)
        {
            ++loadedTiles;
            polygons += mt->header->polyCount;
        }
    }
    Require(loadedTiles == 1 && polygons == tile->Polygons, "local navigation polygon count differs");
    std::cout << "local_move_path=true build=71619 map=" << map << " tile_x=" << tx << " tile_y=" << ty
        << " wdt=" << wdt << " root=" << root << " polygons=" << polygons
        << " start=" << start[0] << ',' << start[1] << ',' << start[2]
        << " end=" << end[0] << ',' << end[1] << ',' << end[2];

    auto fail = [](char const* reason) { std::cout << " status=" << reason << '\n'; };
    float a[]{start[1], start[2], start[0]}, b[]{end[1], end[2], end[0]};
    float extents[]{3.f, 5.f, 3.f}, na[3]{}, nb[3]{};
    dtQueryFilter filter;
    filter.setIncludeFlags(NAV_GROUND);
    filter.setExcludeFlags(NAV_WATER);
    dtPolyRef ar{}, br{};
    auto sa = query->findNearestPoly(a, extents, &filter, &ar, na);
    auto sb = query->findNearestPoly(b, extents, &filter, &br, nb);
    auto world = [](float const* q) { return std::array<float, 3>{q[2], q[0], q[1]}; };
    float da = dtVdist(a, na), db = dtVdist(b, nb);
    if (!dtStatusSucceed(sa) || !dtStatusSucceed(sb) || !ar || !br || !within(world(na)) ||
        !within(world(nb)) || !std::isfinite(da) || !std::isfinite(db) || da > 2.f || db > 2.f)
    {
        fail("projection_unavailable");
        return;
    }

    std::array<dtPolyRef, 256> path{};
    int count = 0;
    auto status = query->findPath(ar, br, na, nb, &filter, path.data(), &count, static_cast<int>(path.size()));
    if (!dtStatusSucceed(status) || dtStatusDetail(status, DT_PARTIAL_RESULT | DT_BUFFER_TOO_SMALL | DT_OUT_OF_NODES) ||
        count <= 0 || count > static_cast<int>(path.size()) || path[0] != ar || path[count - 1] != br)
    {
        fail("path_unavailable");
        return;
    }
    for (int i = 0; i < count; ++i)
    {
        dtMeshTile const* mt{};
        dtPoly const* poly{};
        if (dtStatusFailed(mesh->getTileAndPolyByRef(path[i], &mt, &poly)) || !mt || !poly ||
            poly->getType() != DT_POLYTYPE_GROUND || !(poly->flags & NAV_GROUND) || (poly->flags & NAV_WATER))
        {
            fail("nonground_path");
            return;
        }
    }
    std::array<float, 256 * 3> straight{};
    std::array<unsigned char, 256> flags{};
    int points = 0;
    status = query->findStraightPath(na, nb, path.data(), count, straight.data(), flags.data(), nullptr,
        &points, static_cast<int>(flags.size()));
    if (!dtStatusSucceed(status) || dtStatusDetail(status, DT_BUFFER_TOO_SMALL) ||
        points < 2 || points > static_cast<int>(flags.size()) || !(flags[0] & DT_STRAIGHTPATH_START) ||
        !(flags[points-1] & DT_STRAIGHTPATH_END) || dtVdist(straight.data(), na) >= .01f ||
        dtVdist(straight.data() + (points-1)*3, nb) >= .01f)
    {
        fail("straight_path_unavailable");
        return;
    }
    double length = 0;
    for (int i = 0; i < points; ++i)
    {
        auto pos = world(straight.data() + i*3);
        if ((flags[i] & DT_STRAIGHTPATH_OFFMESH_CONNECTION) || !within(pos))
        {
            fail("nonground_straight_path");
            return;
        }
        if (i)
        {
            auto prior = world(straight.data() + (i-1)*3);
            length += std::hypot(double(pos[0]) - prior[0], double(pos[1]) - prior[1], double(pos[2]) - prior[2]);
        }
    }
    if (!std::isfinite(length) || length <= 0 || length > 10)
    {
        fail("path_length_outside_bound");
        return;
    }
    std::cout << " status=complete start_projection=" << na[2] << ',' << na[0] << ',' << na[1]
        << " end_projection=" << nb[2] << ',' << nb[0] << ',' << nb[1]
        << " start_distance=" << da << " end_distance=" << db << " path_polygons=" << count
        << " path_points=" << points << " length=" << length << '\n';
    for (int i = 0; i < points; ++i)
        std::cout << "path_xyz=" << straight[i*3+2] << ',' << straight[i*3] << ',' << straight[i*3+1] << '\n';
}
void CheckFifthWmoLiquids(VMAP::ModelInstance* models, uint32 count)
{
    auto instance = std::find_if(models, models + count, [](auto const& m) { return m.ID == 138950; });
    Require(instance != models + count && instance->getWorldModel(), "fifth WMO parent unavailable");
    std::vector<VMAP::GroupModel> groups;
    instance->getWorldModel()->GetGroupModels(groups);
    Require(groups.size() == 13, "fifth WMO native group count differs");
    G3D::Matrix3 rotation = G3D::Matrix3::fromEulerAnglesZYX(G3D::toRadians(instance->iRot.y),
        G3D::toRadians(instance->iRot.x), G3D::toRadians(instance->iRot.z));
    struct Wet { uint32 Index, X, Y, Count; };
    constexpr std::array<Wet, 4> expected{{{1,4,5,18}, {2,4,5,19}, {3,12,8,72}, {6,7,10,41}}};
    for (auto const& e : expected)
    {
        auto& group = groups[e.Index];
        std::vector<G3D::Vector3> vertices;
        std::vector<VMAP::MeshTriangle> triangles;
        VMAP::WmoLiquid* liquid = nullptr;
        group.GetMeshData(vertices, triangles, liquid);
        Require(liquid && group.GetLiquidType() == 13, "fifth WMO native liquid missing");
        uint32 width = 0, height = 0;
        G3D::Vector3 corner;
        liquid->GetPosInfo(width, height, corner);
        Require(width == e.X && height == e.Y, "fifth WMO native liquid dimensions differ");
        auto flags = liquid->GetFlagsStorage();
        auto wet = std::find_if(flags, flags + width * height, [](uint8 f) { return (f & 15) != 15; });
        auto dry = std::find_if(flags, flags + width * height, [](uint8 f) { return (f & 15) == 15; });
        Require(wet != flags + width * height && dry != flags + width * height &&
            std::count_if(flags, flags + width * height, [](uint8 f) { return (f & 15) != 15; }) == e.Count,
            "fifth WMO native wet/dry count differs");
        auto center = [&](std::size_t index)
        {
            return G3D::Vector3(corner.x + LIQUID_TILE_SIZE * (index % width + 0.5f),
                corner.y + LIQUID_TILE_SIZE * (index / width + 0.5f), corner.z);
        };
        auto local = center(wet - flags);
        float localHeight = 0, dryHeight = 0;
        Require(group.GetLiquidLevel(local, localHeight) && std::isfinite(localHeight) &&
            !group.GetLiquidLevel(center(dry - flags), dryHeight), "fifth WMO wet/dry query differs");
        auto internal = instance->iPos + rotation * (local * instance->iScale);
        VMAP::LocationInfo location;
        location.hitModel = &group;
        float transformed = 0;
        Require(instance->GetLiquidLevel(internal, location, transformed), "fifth WMO transformed liquid missing");
        local.z = localHeight;
        float expectedHeight = (instance->iPos + rotation * (local * instance->iScale)).z;
        Require(std::isfinite(transformed) && std::abs(transformed - expectedHeight) < 0.002f,
            "fifth WMO transformed height differs");
        auto world = VMAP::VMapMgr2::convertPositionToInternalRep(internal.x, internal.y, transformed);
        std::cout << "fifth_wmo_liquid_group=" << 111106 + e.Index << " parent=138950 group_id=" << group.GetWmoID()
            << " type=13 wet_index=" << wet - flags << " dry_index=" << dry - flags
            << " local_height=" << localHeight << " world_x=" << world.x << " world_y=" << world.y
            << " world_height=" << transformed << " dry_rejected=1\n";
    }
}

void CheckUndergroundEntryPoint(char** argv, bool navigation)
{
    auto parse = [](std::string const& text)
    {
        std::size_t consumed = 0;
        float value = std::stof(text, &consumed);
        Require(consumed == text.size() && std::isfinite(value), "invalid underground entry coordinate");
        return value;
    };
    float x = parse(argv[3]), y = parse(argv[4]), z = parse(argv[5]);
    Require(x == 1676.7099609375f && y == 1678.31005859375f && z == 121.66999816894531f,
        "underground entry requires the exact sixth candidate");
    namespace fs = std::filesystem;
    auto root = fs::canonical(argv[2]);
    auto base = fs::canonical("build-forever-casc/verification");
    Require(root == base / (navigation ? "start-collision-0-28-28-modern-mmap" : "start-collision-0-28-28-native") &&
        root == fs::absolute(argv[2]).lexically_normal() && !fs::exists(root / "maps") &&
        fs::exists(root / "mmaps") == navigation && !fs::is_symlink(fs::symlink_status(root / "vmaps")),
        "unexpected underground native directory");
    if (navigation)
    {
        auto readTerrain = [](fs::path const& path)
        {
            Require(fs::is_regular_file(path) && fs::canonical(path) == path && fs::file_size(path) == 152616,
                "underground MTR2 file differs");
            std::ifstream stream(path, std::ios::binary);
            std::vector<uint8> bytes(152616);
            Require(bool(stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) &&
                stream.peek() == std::char_traits<char>::eof(), "underground MTR2 read failed");
            return bytes;
        };
        auto terrain = readTerrain(root / "modern-0-28-28.mterrain");
        Require(terrain == readTerrain(base / "modern-0-28-28.mterrain"), "underground MTR2 copy differs");
        auto grid = ReadModernTerrain(terrain, 71619, 0, 28, 28, 775971, 777127);
        Require(grid.Layers.empty(), "underground MTR2 unexpectedly wet");
        auto point = TerrainSamplePoint{static_cast<float>((32.0 - x / 533.33333 - 28) * 128),
            static_cast<float>((32.0 - y / 533.33333 - 28) * 128)};
        auto surface = SampleModernTerrain(grid, point);
        Require(surface.AreaId == 154 && !surface.Hole && std::abs(surface.Height - 138.5533905f) < 0.01f,
            "underground modern terrain surface differs");
        std::cout << "underground_mtr2_surface=" << surface.Height << " area=" << surface.AreaId
            << " hole=" << surface.Hole << " liquid_layers=" << grid.Layers.size() << '\n';
    }
    std::size_t files = 0, bytes = 0;
    for (auto const& file : fs::directory_iterator(root / "vmaps"))
    {
        Require(file.is_regular_file() && !file.is_symlink() &&
            (file.path().extension() == ".vmo" || file.path().filename() == "000.vmtree" ||
            file.path().filename() == "000_28_28.vmtile"), "unexpected underground VMAP artifact");
        ++files;
        bytes += file.file_size();
    }
    Require(files == 66 && bytes == 1528587 && fs::file_size(root / "vmaps/000.vmtree") == 9009 &&
        fs::file_size(root / "vmaps/000_28_28.vmtile") == 41206, "underground VMAP inventory differs");

    VMAP::StaticMapTree tree(0, (root / "vmaps").string());
    Require(tree.InitMap(VMAP::VMapMgr2::getMapFileName(0)) && tree.LoadMapTile(28, 28) &&
        tree.isTiled() && tree.numLoadedTiles() == 1, "underground VMAP tile unavailable");
    VMAP::ModelInstance* models = nullptr;
    uint32 instances = 0;
    tree.GetModelInstances(models, instances);
    Require(models && instances == 479, "underground VMAP instance count differs");

    auto at = [&](float elevation) { return VMAP::VMapMgr2::convertPositionToInternalRep(x, y, elevation); };
    auto origin = at(z + 0.5f);
    G3D::Vector3 floorHit;
    G3D::Vector3 ceilingHit;
    float floor = tree.getHeight(origin, 2.5f);
    bool hitFloor = tree.GetObjectHitPos(origin, at(z - 2.f), floorHit, 0.f);
    bool hitCeiling = tree.GetObjectHitPos(origin, at(z + 10.f), ceilingHit, 0.f);
    VMAP::LocationInfo location;
    bool located = tree.GetLocationInfo(origin, location);
    bool clear = tree.isInLineOfSight(origin, at(z + 2.f), VMAP::ModelIgnoreFlags::Nothing);
    Require(hitFloor && hitCeiling && located && location.hitInstance && location.hitModel,
        "underground native floor, ceiling or location not found");
    auto const& instance = *location.hitInstance;
    auto const& group = *location.hitModel;
    Require(instance.ID == 85944 && location.rootId == 712 && group.GetWmoID() == 1490 &&
        instance.iScale == 1.f && group.GetLiquidType() == 0, "underground native WMO identity differs");
    auto inverse = G3D::Matrix3::fromEulerAnglesZYX(G3D::toRadians(instance.iRot.y),
        G3D::toRadians(instance.iRot.x), G3D::toRadians(instance.iRot.z)).inverse();
    auto local = inverse * (origin - instance.iPos);
    float down = 2.5f, up = 9.5f;
    bool groupDown = group.IntersectRay(G3D::Ray(local, inverse * G3D::Vector3(0,0,-1)), down, false);
    bool groupUp = group.IntersectRay(G3D::Ray(local, inverse * G3D::Vector3(0,0,1)), up, false);
    Require(groupDown && groupUp, "underground source group local ray missing");
    float groupFloor = origin.z - down, groupCeiling = origin.z + up;
    std::cout << "underground_entry_point_probed=true map=0 tile_x=28 tile_y=28 world_x=" << x
        << " world_y=" << y << " saved_z=" << z << " instances=" << instances
        << " parent=" << instance.ID << " root_id=" << location.rootId << " group_id=" << group.GetWmoID()
        << " floor=" << floor << " down_hit=" << floorHit.z << " ceiling=" << ceilingHit.z
        << " location_ground=" << location.ground_Z << " group_floor=" << groupFloor
        << " group_ceiling=" << groupCeiling << " headroom=" << ceilingHit.z - floor
        << " vertical_los=" << clear << " nav_status=unavailable not_entry_authorization=true\n";
    Require(std::isfinite(floor) && std::isfinite(ceilingHit.z) &&
        std::abs(floor - 121.670416348f) < 0.01f && std::abs(ceilingHit.z - 128.306157695f) < 0.01f &&
        std::abs(floor - floorHit.z) < 0.01f && std::abs(location.ground_Z - floor) < 0.01f &&
        std::abs(groupFloor - floor) < 0.01f && std::abs(groupCeiling - ceilingHit.z) < 0.01f &&
        ceilingHit.z - floor > 2.f && clear, "underground native collision evidence differs");
    if (navigation)
    {
        float targetX = x - 4.f, targetY = y + 3.f;
        auto targetAt = [&](float elevation)
            { return VMAP::VMapMgr2::convertPositionToInternalRep(targetX, targetY, elevation); };
        // Independent projection of source group 110655 at this exact XY identifies the lower surface.
        auto targetOrigin = targetAt(120.718853f + 0.5f);
        G3D::Vector3 targetFloorHit, targetCeilingHit;
        VMAP::LocationInfo targetInfo;
        float targetFloor = tree.getHeight(targetOrigin, 2.5f);
        bool targetHit = tree.GetObjectHitPos(targetOrigin, targetAt(118.718853f), targetFloorHit, 0.f);
        bool targetRoof = tree.GetObjectHitPos(targetOrigin, targetAt(134.f), targetCeilingHit, 0.f);
        bool targetLocated = tree.GetLocationInfo(targetOrigin, targetInfo);
        bool targetClear = tree.isInLineOfSight(targetOrigin, targetAt(122.718853f), VMAP::ModelIgnoreFlags::Nothing);
        Require(targetHit && targetRoof && targetLocated && targetInfo.hitInstance && targetInfo.hitModel &&
            targetInfo.hitInstance->ID == 85944 && targetInfo.rootId == 712 && targetInfo.hitModel->GetWmoID() == 1490 &&
            std::isfinite(targetFloor) && std::abs(targetFloor - 120.718853f) < 0.01f &&
            std::abs(targetFloor - targetFloorHit.z) < 0.01f && std::abs(targetFloor - targetInfo.ground_Z) < 0.01f &&
            std::abs(targetCeilingHit.z - 132.038927f) < 0.01f && targetClear,
            "underground target native group or floor/ceiling differs");
        std::cout << "underground_target_probed=true world_x=" << targetX << " world_y=" << targetY
            << " floor=" << targetFloor << " ceiling=" << targetCeilingHit.z << " parent=" << targetInfo.hitInstance->ID
            << " root_id=" << targetInfo.rootId << " group_id=" << targetInfo.hitModel->GetWmoID()
            << " vertical_los=" << targetClear << '\n';

        fs::current_path(root);
        sConfigMgr->Configure("mmap-probe.conf", {});
        Require(sConfigMgr->LoadAppConfigs(), "underground MMAP config unavailable");
        auto mesh = MMAP::MMapMgr::LoadNavMesh(0);
        Require(mesh && MMAP::MMapMgr::LoadTile(mesh.get(), 0, 28, 28), "underground MMAP tile unavailable");
        auto query = MMAP::MMapMgr::CreateNavMeshQuery(mesh.get());
        Require(query != nullptr, "underground Detour query unavailable");
        unsigned tiles = 0, polygons = 0, ground = 0, water = 0;
        dtNavMesh const& loaded = *mesh;
        for (int i = 0; i < loaded.getMaxTiles(); ++i)
        {
            auto const* tile = loaded.getTile(i);
            if (!tile || !tile->header)
                continue;
            ++tiles;
            polygons += tile->header->polyCount;
            for (int j = 0; j < tile->header->polyCount; ++j)
            {
                ground += (tile->polys[j].flags & NAV_GROUND) != 0;
                water += (tile->polys[j].flags & NAV_WATER) != 0;
            }
        }
        Require(tiles == 1 && polygons && ground == polygons && !water, "underground dry Detour flags differ");
        float start[]{y, floor, x}, end[]{targetY, targetFloor, targetX}, extents[]{2.f, 2.f, 2.f};
        float nearestStart[3]{}, nearestEnd[3]{};
        dtQueryFilter filter;
        filter.setIncludeFlags(NAV_GROUND);
        dtPolyRef startRef{}, endRef{};
        auto startStatus = query->findNearestPoly(start, extents, &filter, &startRef, nearestStart);
        auto endStatus = query->findNearestPoly(end, extents, &filter, &endRef, nearestEnd);
        Require(dtStatusSucceed(startStatus) && dtStatusSucceed(endStatus), "underground nearest query failed");
        bool nearFloor = startRef && endRef && dtVdist(start, nearestStart) <= 2.f && dtVdist(end, nearestEnd) <= 2.f &&
            std::abs(nearestStart[1] - floor) <= 1.5f && std::abs(nearestEnd[1] - targetFloor) <= 1.5f;
        std::array<dtPolyRef,256> path{};
        int count = 0, points = 0;
        bool found = false;
        if (nearFloor)
        {
            auto status = query->findPath(startRef, endRef, nearestStart, nearestEnd, &filter, path.data(), &count,
                static_cast<int>(path.size()));
            if (dtStatusSucceed(status) && !dtStatusDetail(status, DT_PARTIAL_RESULT) &&
                !dtStatusDetail(status, DT_BUFFER_TOO_SMALL) && count > 0 && path[count-1] == endRef)
            {
                std::array<float,256*3> straight{};
                std::array<unsigned char,256> flags{};
                status = query->findStraightPath(nearestStart, nearestEnd, path.data(), count, straight.data(),
                    flags.data(), nullptr, &points, static_cast<int>(flags.size()));
                found = dtStatusSucceed(status) && !dtStatusDetail(status, DT_BUFFER_TOO_SMALL) && points >= 2 &&
                    (flags.front() & DT_STRAIGHTPATH_START) && (flags[points-1] & DT_STRAIGHTPATH_END) &&
                    dtVdist(straight.data(), nearestStart) < .01f &&
                    dtVdist(straight.data()+3*(points-1), nearestEnd) < .01f;
            }
        }
        std::cout << "underground_nav_probed=true map=0 tile_x=28 tile_y=28 mmap_tiles=" << tiles
            << " polygons=" << polygons << " ground=" << ground << " water=" << water
            << " start_found=" << bool(startRef) << " target_found=" << bool(endRef)
            << " near_floor=" << nearFloor;
        if (startRef && endRef)
            std::cout << " start_world=" << nearestStart[2] << ',' << nearestStart[0] << ',' << nearestStart[1]
                << " target_world=" << nearestEnd[2] << ',' << nearestEnd[0] << ',' << nearestEnd[1]
                << " start_distance=" << dtVdist(start,nearestStart) << " target_distance=" << dtVdist(end,nearestEnd);
        std::cout << " path_found=" << found << " path_polygons=" << count << " path_points=" << points
            << " not_entry_authorization=true\n";
        Require(nearFloor && found, "underground Detour path or floor projection not verified");
    }
    tree.UnloadMapTile(28, 28);
    tree.UnloadMap();
}

void CheckEntryPoint(char** argv, std::string_view mode)
{
    bool const second = mode == "--entry-point-1-32-37";
    bool const third = mode == "--entry-point-0-31-43";
    bool const fifthNav = mode == "--modern-nav-entry-point-1-30-12";
    bool const modernNav = fifthNav || mode == "--modern-nav-entry-point-1-39-33";
    bool const fifth = fifthNav || mode == "--modern-entry-point-1-30-12";
    bool const modern = fifth || modernNav || mode == "--modern-entry-point-1-39-33";
    uint32 const map = second || modern ? 1 : 0;
    uint32 const tileX = fifth ? 30 : modern ? 39 : third ? 31 : 32;
    uint32 const tileY = fifth ? 12 : modern ? 33 : third ? 43 : second ? 37 : 48;
    uint32 const expectedInstances = fifth ? 617 : modern ? 544 : third ? 985 : second ? 315 : 4469;
    auto parse = [](std::string const& text)
    {
        std::size_t consumed = 0;
        float value = std::stof(text, &consumed);
        Require(consumed == text.size() && std::isfinite(value), "invalid entry coordinate");
        return value;
    };
    float x = parse(argv[3]), y = parse(argv[4]), z = parse(argv[5]);
    Require(std::floor(32.0 - double(y) / 533.33333) == tileX &&
        std::floor(32.0 - double(x) / 533.33333) == tileY, "entry point outside verified tile");

    auto root = std::filesystem::canonical(argv[2]);
    if (fifth)
    {
        Require(x == 10311.2998046875f && y == 832.4630126953125f && z == 1326.4100341796875f,
            "fifth entry requires the exact source candidate");
        Require(root == std::filesystem::canonical("build-forever-casc/verification") /
            (fifthNav ? "start-collision-1-30-12-modern-mmap" : "start-collision-1-30-12-native") &&
            root == std::filesystem::absolute(argv[2]).lexically_normal(),
            "unexpected fifth native directory");
        Require(!std::filesystem::is_symlink(std::filesystem::symlink_status(root / "vmaps")),
            "unsafe fifth VMAP directory");
        std::size_t files = 0, bytes = 0;
        for (auto const& file : std::filesystem::directory_iterator(root / "vmaps"))
        {
            Require(file.is_regular_file() && !file.is_symlink() &&
                (file.path().extension() == ".vmo" || file.path().filename() == "001.vmtree" ||
                file.path().filename() == "001_30_12.vmtile"), "unexpected fifth VMAP artifact");
            ++files;
            bytes += file.file_size();
        }
        Require(files == 97 && bytes == 1605041 &&
            std::filesystem::file_size(root / "vmaps/001.vmtree") == 12549 &&
            std::filesystem::file_size(root / "vmaps/001_30_12.vmtile") == 53074,
            "fifth native VMAP file inventory differs");
    }
    GridTerrainData terrain;
    float height = 0;
    uint32 area = 0;
    std::size_t layers = 0;
    bool hole = false;
    float targetX = x + 4.f, targetY = y + 3.f, targetZ = 0.f;
    bool targetAvailable = false;
    if (modern)
    {
        if (modernNav)
            Require(root == std::filesystem::canonical("build-forever-casc/verification") /
                (fifthNav ? "start-collision-1-30-12-modern-mmap" : "start-collision-1-39-33-modern-mmap"),
                "unexpected modern navigation directory");
        Require(!std::filesystem::exists(root / "maps") &&
            std::filesystem::exists(root / "mmaps") == modernNav, "modern entry directory type differs");
        auto terrainFile = root / (fifth ? "modern-1-30-12.mterrain" : "modern-1-39-33.mterrain");
        if (fifth)
            Require(!std::filesystem::is_symlink(std::filesystem::symlink_status(terrainFile)) &&
                std::filesystem::file_size(terrainFile) == 159623, "fifth MTR2 file differs");
        std::ifstream stream(terrainFile, std::ios::binary | std::ios::ate);
        auto size = stream.tellg();
        Require(stream && size > 0 && size <= 8 * 1024 * 1024, "invalid modern terrain size");
        std::vector<uint8> bytes(static_cast<std::size_t>(size));
        stream.seekg(0);
        Require(bool(stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) &&
            stream.peek() == std::char_traits<char>::eof(), "unable to read exact modern terrain file");
        if (fifth)
        {
            std::ifstream original(root.parent_path() / terrainFile.filename(), std::ios::binary);
            std::vector<uint8> source(bytes.size());
            Require(bool(original.read(reinterpret_cast<char*>(source.data()), source.size())) &&
                original.peek() == std::char_traits<char>::eof() && source == bytes, "fifth MTR2 copy differs");
        }
        auto grid = ReadModernTerrain(bytes, 71619, map, tileX, tileY, 782779, fifth ? 784305 : 786440);
        TerrainSamplePoint point{ static_cast<float>((32.0 - x / 533.33333 - tileY) * 128),
            static_cast<float>((32.0 - y / 533.33333 - tileX) * 128) };
        auto sample = SampleModernTerrain(grid, point);
        height = sample.Height;
        area = sample.AreaId;
        hole = sample.Hole;
        unsigned r = static_cast<unsigned>(point.Row) / 8, c = static_cast<unsigned>(point.Column) / 8;
        layers = QueryLiquidLayers(grid.Layers, static_cast<uint16>(r * 16 + c),
            point.Column - c * 8, point.Row - r * 8).size();
        Require(!hole, "modern entry terrain is a hole");
        if (modernNav && std::floor(32.0 - double(targetY) / 533.33333) == tileX &&
            std::floor(32.0 - double(targetX) / 533.33333) == tileY)
        {
            TerrainSamplePoint target{ static_cast<float>((32.0 - targetX / 533.33333 - tileY) * 128),
                static_cast<float>((32.0 - targetY / 533.33333 - tileX) * 128) };
            auto end = SampleModernTerrain(grid, target);
            unsigned tr = static_cast<unsigned>(target.Row) / 8, tc = static_cast<unsigned>(target.Column) / 8;
            targetAvailable = !end.Hole && QueryLiquidLayers(grid.Layers, static_cast<uint16>(tr * 16 + tc),
                target.Column - tc * 8, target.Row - tr * 8).empty();
            targetZ = end.Height;
        }
    }
    else
    {
        auto mapFile = root / (third ? "maps/0004331.map" : second ? "maps/0013732.map" : "maps/0004832.map");
        Require(terrain.Load(mapFile.string()) == TerrainMapDataReadResult::Success,
            "entry MAPS load failed");
        height = terrain.getHeight(x, y);
        area = terrain.getArea(x, y);
    }
    Require(std::isfinite(height) && height != INVALID_HEIGHT && std::abs(double(z) - height) <= 1.0,
        "entry height differs from terrain");

    VMAP::StaticMapTree tree(map, (root / "vmaps").string());
    Require(tree.InitMap(VMAP::VMapMgr2::getMapFileName(map)) && tree.LoadMapTile(tileY, tileX) &&
        tree.numLoadedTiles() == 1 && tree.isTiled(), "entry VMAP tile unavailable");
    VMAP::ModelInstance* models = nullptr;
    uint32 instances = 0;
    tree.GetModelInstances(models, instances);
    Require(models && instances == expectedInstances, "entry VMAP is not the verified tile");
    auto internal = [&](float elevation) { return VMAP::VMapMgr2::convertPositionToInternalRep(x, y, elevation); };
    float staticHeight = tree.getHeight(internal(z + 5.0f), 10.0f);
    bool staticHit = std::isfinite(staticHeight);
    Require(staticHit ? staticHeight >= z - 5.0f && staticHeight <= z + 5.0f :
        std::isinf(staticHeight) && staticHeight > 0, "invalid static ray result");
    bool clear = tree.isInLineOfSight(internal(z + 0.5f), internal(z + 2.0f), VMAP::ModelIgnoreFlags::Nothing);
    if (fifth)
        CheckFifthWmoLiquids(models, instances);
    tree.UnloadMapTile(tileY, tileX);
    tree.UnloadMap();

    if (modern && !modernNav)
    {
        std::cout << "modern_entry_point_probed=true map=" << map << " tile_x=" << tileX
            << " tile_y=" << tileY << " world_x=" << x << " world_y=" << y << " saved_z=" << z
            << " terrain_height=" << height << " area=" << area << " hole=" << hole
            << " liquid_layers=" << layers << " static_hit=" << staticHit << " static_height=";
        if (staticHit)
            std::cout << staticHeight;
        else
            std::cout << "none";
        std::cout << " vertical_los=" << clear << " nav_status=unavailable not_entry_authorization=true\n";
        return;
    }

    std::filesystem::current_path(root);
    sConfigMgr->Configure("mmap-probe.conf", {});
    Require(sConfigMgr->LoadAppConfigs(), "entry MMAP config unavailable");
    auto mesh = MMAP::MMapMgr::LoadNavMesh(map);
    Require(mesh && MMAP::MMapMgr::LoadTile(mesh.get(), map, tileY, tileX), "entry MMAP tile unavailable");
    auto query = MMAP::MMapMgr::CreateNavMeshQuery(mesh.get());
    Require(query != nullptr, "entry Detour query unavailable");
    float point[]{ y, z, x };
    float extents[]{ 3.0f, 5.0f, 3.0f };
    float nearest[3]{};
    dtQueryFilter filter;
    filter.setIncludeFlags(NAV_GROUND);
    dtPolyRef poly = 0;
    dtStatus status = query->findNearestPoly(point, extents, &filter, &poly, nearest);
    Require(dtStatusSucceed(status), "entry nearest polygon query failed");
    if (poly)
        Require(std::isfinite(nearest[0]) && std::isfinite(nearest[1]) && std::isfinite(nearest[2]),
            "entry polygon projection is nonfinite");

    if (modernNav)
    {
        unsigned tiles = 0, polygons = 0, ground = 0, water = 0;
        dtNavMesh const& loaded = *mesh;
        for (int i = 0; i < loaded.getMaxTiles(); ++i)
        {
            auto const* tile = loaded.getTile(i);
            if (!tile || !tile->header)
                continue;
            ++tiles;
            polygons += tile->header->polyCount;
            for (int j = 0; j < tile->header->polyCount; ++j)
            {
                ground += (tile->polys[j].flags & NAV_GROUND) != 0;
                water += (tile->polys[j].flags & NAV_WATER) != 0;
            }
        }
        Require(tiles == 1 && polygons && ground && water, "modern MMAP flags or tile count differ");
        std::cout << "modern_nav_entry_point_probed=true map=" << map << " tile_x=" << tileX
            << " tile_y=" << tileY << " world_x=" << x << " world_y=" << y << " saved_z=" << z
            << " terrain_height=" << height << " area=" << area << " hole=" << hole
            << " liquid_layers=" << layers << " static_hit=" << staticHit << " static_height=";
        if (staticHit)
            std::cout << staticHeight;
        else
            std::cout << "none";
        std::cout << " vertical_los=" << clear << " mmap_tiles=" << tiles << " polygons=" << polygons
            << " ground=" << ground << " water=" << water << " nav_found=" << bool(poly);
        if (poly)
            std::cout << " nearest_world=" << nearest[2] << ',' << nearest[0] << ',' << nearest[1]
                << " nav_distance=" << dtVdist(point, nearest)
                << " nav_near_candidate=" << (dtVdist(point, nearest) <= 5.0f);

        bool pathFound = false;
        int count = 0, points = 0;
        float endPoint[]{ targetY, targetZ, targetX }, nearestEnd[3]{};
        if (poly && targetAvailable && dtVdist(point, nearest) <= 5.f)
        {
            dtPolyRef endRef{};
            dtStatus endStatus = query->findNearestPoly(endPoint, extents, &filter, &endRef, nearestEnd);
            if (dtStatusSucceed(endStatus) && endRef && dtVdist(endPoint, nearestEnd) <= 5.f)
            {
                std::array<dtPolyRef, 256> path{};
                dtStatus pathStatus = query->findPath(poly, endRef, nearest, nearestEnd, &filter,
                    path.data(), &count, static_cast<int>(path.size()));
                if (dtStatusSucceed(pathStatus) && !dtStatusDetail(pathStatus, DT_PARTIAL_RESULT | DT_BUFFER_TOO_SMALL) &&
                    count > 0 && path[0] == poly && path[count - 1] == endRef)
                {
                    std::array<float, 256 * 3> straight{};
                    std::array<unsigned char, 256> flags{};
                    dtStatus straightStatus = query->findStraightPath(nearest, nearestEnd, path.data(), count,
                        straight.data(), flags.data(), nullptr, &points, static_cast<int>(flags.size()));
                    pathFound = dtStatusSucceed(straightStatus) && !dtStatusDetail(straightStatus, DT_BUFFER_TOO_SMALL) &&
                        points >= 2 && (flags[points - 1] & DT_STRAIGHTPATH_END) &&
                        dtVdist(straight.data() + (points - 1) * 3, nearestEnd) < .01f;
                }
            }
        }
        std::cout << " path_found=" << pathFound;
        if (pathFound)
            std::cout << " path_polygons=" << count << " path_points=" << points
                << " path_end_source=" << targetX << ',' << targetY << ',' << targetZ
                << " path_end_world=" << nearestEnd[2] << ',' << nearestEnd[0] << ',' << nearestEnd[1];
        std::cout << " not_entry_authorization=true\n";
        return;
    }

    std::cout << "entry_point_probed=true map=" << map << " tile_x=" << tileX << " tile_y=" << tileY
        << " world_x=" << x << " world_y=" << y
        << " saved_z=" << z << " terrain_height=" << height << " area=" << area
        << " static_hit=" << staticHit << " static_height=";
    if (staticHit)
        std::cout << staticHeight;
    else
        std::cout << "none";

    std::cout << " vertical_los=" << clear << " nav_found=" << bool(poly);
    if (poly)
        std::cout << " nearest_world=" << nearest[2] << ',' << nearest[0] << ',' << nearest[1]
            << " nav_distance=" << dtVdist(point, nearest)
            << " nav_near_candidate=" << (dtVdist(point, nearest) <= 5.0f);

    std::cout << " not_entry_authorization=true\n";
}
}

int main(int argc, char** argv)
{
    std::string_view mode = argc > 1 ? argv[1] : "";
    bool undergroundNav = argc == 6 && mode == "--underground-nav-entry-point-0-28-28";
    bool undergroundEntry = undergroundNav || (argc == 6 && mode == "--underground-entry-point-0-28-28");
    bool entryPoint = argc == 6 && (mode == "--entry-point" || mode == "--entry-point-1-32-37" ||
        mode == "--entry-point-0-31-43" || mode == "--modern-entry-point-1-39-33" ||
        mode == "--modern-entry-point-1-30-12" ||
        mode == "--modern-nav-entry-point-1-39-33" || mode == "--modern-nav-entry-point-1-30-12");
    bool surfaceSamples = argc == 7 && mode == "--surface-samples";
    bool staticSamples = argc == 11 && mode == "--static-samples";
    bool localMovePath = argc == 13 && mode == "--local-move-path";
    if (!entryPoint && !undergroundEntry && !surfaceSamples && !staticSamples && !localMovePath && argc != 3 && argc != 4 &&
        !(argc == 8 && std::string(argv[1]) == "--map-only"))
    {
        std::cerr << "Usage: forever_runtime_probe <verified-map> <verified-vmaps-dir> [mmap-data-dir]\n"
            "       forever_runtime_probe --local-move-path map tileX tileY wdt root sx sy sz ex ey ez\n"
            "       forever_runtime_probe --surface-samples map tileX tileY wdt root < XY rows\n"
            "       forever_runtime_probe --static-samples map tileX tileY wdt root startX startY startZ orientation < XYZ rows\n"
            "       forever_runtime_probe --entry-point <verified-pilot-data-dir> x y z\n"
            "       forever_runtime_probe --entry-point-1-32-37 <verified-second-data-dir> x y z\n"
            "       forever_runtime_probe --entry-point-0-31-43 <verified-third-data-dir> x y z\n"
            "       forever_runtime_probe --modern-entry-point-1-39-33 <verified-fourth-data-dir> x y z\n"
            "       forever_runtime_probe --modern-entry-point-1-30-12 <verified-fifth-data-dir> x y z\n"
            "       forever_runtime_probe --modern-nav-entry-point-1-39-33 <verified-modern-mmap-dir> x y z\n"
            "       forever_runtime_probe --modern-nav-entry-point-1-30-12 <verified-fifth-mmap-dir> x y z\n"
            "       forever_runtime_probe --underground-entry-point-0-28-28 <verified-sixth-native-dir> x y z\n"
            "       forever_runtime_probe --underground-nav-entry-point-0-28-28 <verified-sixth-mmap-dir> x y z\n";
        return 2;
    }
    try
    {
        std::cout << std::setprecision(9);
        if (localMovePath)
        {
            CheckLocalMovePath(argv);
            return 0;
        }
        if (staticSamples)
        {
            CheckStaticSamples(argv);
            return 0;
        }
        if (surfaceSamples)
        {
            CheckSurfaceSamples(argv);
            return 0;
        }
        if (undergroundEntry)
        {
            CheckUndergroundEntryPoint(argv, undergroundNav);
            return 0;
        }
        if (entryPoint)
        {
            CheckEntryPoint(argv, mode);
            return 0;
        }
        if (argc == 8)
        {
            CheckMapOnly(argv);
            return 0;
        }
        CheckTerrain(argv[1]);
        CheckVmap(argv[2]);
        if (argc == 4)
            CheckMmap(argv[1], argv[3]);
        std::cout << "native_runtime_verified=true\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
