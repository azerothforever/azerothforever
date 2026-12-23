/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "GridTerrainData.h"
#include "MapTree.h"
#include "ModelIgnoreFlags.h"
#include "ModelInstance.h"
#include "VMapDefinitions.h"
#include "VMapMgr2.h"
#include "WorldModel.h"
#include <G3D/Matrix3.h>
#include <G3D/Ray.h>
#include <G3D/Vector3.h>
#include <G3D/g3dmath.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
void Require(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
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
}

int main(int argc, char** argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: forever_runtime_probe <verified-map> <verified-vmaps-dir>\n";
        return 2;
    }
    try
    {
        std::cout << std::setprecision(9);
        CheckTerrain(argv[1]);
        CheckVmap(argv[2]);
        std::cout << "native_runtime_verified=true\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
