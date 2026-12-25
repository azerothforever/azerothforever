/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * AzerothForever local CASC probe.
 */

#include "Terrain.h"
#include "Wdc5.h"
#include <CascLib.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
constexpr DWORD TargetBuild = 71619;

std::uint32_t Read32(std::span<std::uint8_t const> bytes, std::size_t offset)
{
    if (offset > bytes.size() || bytes.size() - offset < 4)
        throw std::runtime_error("truncated WDC5 metadata");

    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
        value |= std::uint32_t(bytes[offset + i]) << (8 * i);

    return value;
}

std::optional<std::size_t> ReportReadableMetadata(HANDLE file, ULONGLONG size)
{
    constexpr std::size_t HeaderBytes = 204;
    std::vector<std::uint8_t> header(HeaderBytes);
    DWORD read = 0;
    if (size < HeaderBytes || !CascSetFilePointer64(file, 0, nullptr, FILE_BEGIN) ||
        !CascReadFile(file, header.data(), static_cast<DWORD>(header.size()), &read) || read != header.size())
    {
        std::cerr << "No complete readable WDC5 header.\n";
        return std::nullopt;
    }

    if (Read32(header, 0) != 0x35434457 || Read32(header, 4) != 5)
    {
        std::cerr << "Not a WDC5 version 5 header.\n";
        return std::nullopt;
    }

    std::uint32_t sections = Read32(header, 200);
    std::cout << "partial_metadata=true layoutHash=0x" << std::hex << std::uppercase << Read32(header, 156)
        << std::dec << " records_declared=" << Read32(header, 136) << " fieldCount=" << Read32(header, 140)
        << " recordSize=" << Read32(header, 144) << " sections_declared=" << sections
        << " flags_and_index=0x" << std::hex << Read32(header, 172)
        << std::dec << " packedOffset=" << Read32(header, 180) << " parentCount=" << Read32(header, 184)
        << " columnBytes=" << Read32(header, 188) << " commonBytes=" << Read32(header, 192)
        << " palletBytes=" << Read32(header, 196) << '\n';
    std::uint64_t bytes = std::uint64_t(sections) * 40;
    if (bytes > size - HeaderBytes || bytes > 128ULL * 1024 * 1024)
        return std::nullopt;

    std::vector<std::uint8_t> headers(static_cast<std::size_t>(bytes));
    if (headers.empty() || !CascReadFile(file, headers.data(), static_cast<DWORD>(headers.size()), &read) ||
        read != headers.size())
        return std::nullopt;

    std::optional<std::size_t> firstEncrypted;
    for (std::size_t offset = 0; offset < headers.size(); offset += 40)
    {
        bool encrypted = Read32(headers, offset) != 0 || Read32(headers, offset + 4) != 0;
        if (encrypted && !firstEncrypted)
            firstEncrypted = Read32(headers, offset + 8);

        std::cout << "section=" << offset / 40 << " encrypted=" << encrypted
            << " fileOffset=" << Read32(headers, offset + 8) << " records=" << Read32(headers, offset + 12)
            << " stringBytes=" << Read32(headers, offset + 16) << " idBytes=" << Read32(headers, offset + 24)
            << " copies=" << Read32(headers, offset + 36) << '\n';
    }

    return firstEncrypted;
}

std::vector<std::uint8_t> ReadTerrainFile(HANDLE storage, std::uint32_t fileDataId,
    std::size_t maxBytes = CollisionPlanBudget::MaxFile)
{
    HANDLE raw = nullptr;
    if (!CascOpenFile(storage, CASC_FILE_DATA_ID(fileDataId), CASC_LOCALE_ZHCN,
            CASC_OPEN_BY_FILEID | CASC_STRICT_DATA_CHECK, &raw))
        throw std::runtime_error("unable to open local terrain FileDataID");

    std::unique_ptr<void, decltype(&CascCloseFile)> file(raw, &CascCloseFile);
    ULONGLONG size = 0;
    if (!CascGetFileSize64(file.get(), &size) || size == 0 || size > CollisionPlanBudget::MaxFile || size > maxBytes)
        throw std::runtime_error("invalid local terrain file size");

    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    DWORD read = 0;
    if (!CascReadFile(file.get(), data.data(), static_cast<DWORD>(data.size()), &read) || read != data.size())
        throw std::runtime_error("unable to read complete local terrain data");

    return data;
}

std::string_view AssetReadFailure(DWORD error, std::string_view fallback)
{
    if (error == ERROR_FILE_ENCRYPTED)
        return "encrypted_unavailable";

    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
        return "not_found_local";

    if (error == ERROR_FILE_OFFLINE)
        return "offline_unavailable";

    return fallback;
}

void ReportDisplayAssetHeaders(HANDLE storage, std::vector<std::uint32_t> const& ids)
{
    constexpr ULONGLONG MaxAssetBytes = 512ULL * 1024 * 1024;
    std::cout << "display_asset_headers=true build=" << TargetBuild << " requested=" << ids.size() << '\n';
    for (auto id : ids)
    {
        HANDLE raw = nullptr;
        ULONGLONG size = 0;
        DWORD read = 0;
        DWORD error = 0;
        std::string_view status;
        if (!CascOpenFile(storage, CASC_FILE_DATA_ID(id), CASC_LOCALE_ZHCN,
                CASC_OPEN_BY_FILEID | CASC_STRICT_DATA_CHECK, &raw))
        {
            error = GetCascError();
            status = AssetReadFailure(error, "open_unavailable");
        }
        else
        {
            std::unique_ptr<void, decltype(&CascCloseFile)> file(raw, &CascCloseFile);
            if (!CascGetFileSize64(file.get(), &size))
            {
                error = GetCascError();
                size = 0;
                status = AssetReadFailure(error, "size_unavailable");
            }
            else if (!size || size > MaxAssetBytes)
                status = "size_outside_limit";
            else
            {
                std::array<std::uint8_t, 12> prefix{};
                DWORD requested = static_cast<DWORD>(std::min<ULONGLONG>(size, prefix.size()));
                if (!CascReadFile(file.get(), prefix.data(), requested, &read) || read != requested)
                {
                    error = GetCascError();
                    status = AssetReadFailure(error, "read_unavailable");
                }
                else
                    status = ClassifyDisplayAssetHeader(std::span(prefix).first(read), size);
            }
        }

        std::cout << "assetFileDataId=" << id << " status=" << status << " size=" << size
            << " prefix_bytes=" << read << " error=" << error << '\n';
    }
}

void WriteVerificationArtifact(std::filesystem::path const& output, std::span<std::uint8_t const> bytes,
    std::string_view extension)
{
    std::filesystem::path base = std::filesystem::canonical("build-forever-casc/verification");
    std::filesystem::path parent = std::filesystem::canonical(output.parent_path());
    std::filesystem::path relative = std::filesystem::relative(parent, base);
    if (relative.empty() || *relative.begin() == ".." || output.extension().string() != extension ||
        std::filesystem::exists(std::filesystem::symlink_status(output)))
        throw std::runtime_error("artifact output must be new and inside the verification directory");

    std::ofstream stream(output, std::ios::binary);
    if (!stream.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("unable to write verification artifact");

    stream.close();
    if (!stream)
        throw std::runtime_error("unable to finalize verification artifact");
}

std::string RawModelName(std::uint32_t id)
{
    std::ostringstream name;
    name << "FILE" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << id << ".xxx";
    return name.str();
}

void ExportM2Tile(HANDLE storage, WdtTile const& tile, std::filesystem::path const& directory,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY)
{
    auto base = std::filesystem::canonical("build-forever-casc/verification");
    auto target = std::filesystem::canonical(directory);
    auto relative = std::filesystem::relative(target, base);
    if (relative.empty() || relative == "." || *relative.begin() == ".." ||
        !std::filesystem::is_directory(target) || !std::filesystem::is_empty(target))
        throw std::runtime_error("M2 tile output must be an empty verification subdirectory");

    std::vector<M2Placement> placements;
    std::size_t wmoCount = 0;
    for (auto id : {tile.Obj0Adt, tile.Obj1Adt})
    {
        if (!id)
            continue;

        ObjectReferences refs = ReadObjectReferences(ReadTerrainFile(storage, id));
        if (refs.LegacyNameCount || refs.M2Placements.size() != refs.DoodadCount)
            throw std::runtime_error("unsupported object name reference in tile");

        placements.insert(placements.end(), refs.M2Placements.begin(), refs.M2Placements.end());
        wmoCount += refs.WmoCount;
    }

    auto unique = DeduplicateM2Placements(placements);
    std::map<std::uint32_t, std::vector<M2Placement const*>> models;
    for (auto const& placement : unique)
        models[placement.FileDataId].push_back(&placement);

    std::vector<std::uint8_t> placementBytes;
    std::size_t collisionModels = 0, collisionInstances = 0, emptyModels = 0, emptyInstances = 0;
    for (auto const& [id, instances] : models)
    {
        try
        {
            auto data = ReadTerrainFile(storage, id);
            if (!ReadM2Collision(data).Triangles)
            {
                ++emptyModels;
                emptyInstances += instances.size();
                continue;
            }

            std::string name = RawModelName(id);
            WriteVerificationArtifact(target / name, SerializeRawM2(data), ".xxx");
            ++collisionModels;
            for (auto const* placement : instances)
            {
                auto bytes = SerializeSingleM2Placement(*placement, mapId, tileX, tileY, name);
                placementBytes.insert(placementBytes.end(), bytes.begin(), bytes.end());
                ++collisionInstances;
            }
        }
        catch (std::runtime_error const& error)
        {
            throw std::runtime_error("M2 FileDataID " + std::to_string(id) + ": " + error.what());
        }
    }

    if (placementBytes.empty())
        throw std::runtime_error("tile has no M2 collision instances to export");

    WriteVerificationArtifact(target / "dir_bin", placementBytes, "");
    std::cout << "m2_tile_exported=true source_instances=" << placements.size() << " unique_models=" << models.size()
        << " duplicate_instances=" << placements.size() - unique.size() << " collision_models=" << collisionModels
        << " collision_instances=" << collisionInstances << " empty_models=" << emptyModels
        << " empty_instances=" << emptyInstances << " omitted_wmo_instances=" << wmoCount << " complete_vmap=false\n";
}

void ExportSingleWmo(HANDLE storage, WdtTile const& tile, std::filesystem::path const& directory,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, bool liquidSample = false)
{
    auto base = std::filesystem::canonical("build-forever-casc/verification");
    auto target = std::filesystem::canonical(directory);
    auto relative = std::filesystem::relative(target, base);
    if (relative.empty() || relative == "." || *relative.begin() == ".." ||
        !std::filesystem::is_directory(target) || !std::filesystem::is_empty(target))
        throw std::runtime_error("WMO output must be an empty verification subdirectory");

    std::vector<WmoPlacement> placements;
    for (auto id : {tile.Obj0Adt, tile.Obj1Adt})
    {
        if (!id)
            continue;
        auto refs = ReadObjectReferences(ReadTerrainFile(storage, id));
        if (refs.LegacyNameCount || refs.WmoPlacements.size() != refs.WmoCount)
            throw std::runtime_error("unsupported WMO name reference");
        placements.insert(placements.end(), refs.WmoPlacements.begin(), refs.WmoPlacements.end());
    }

    std::vector<std::uint8_t> dir;
    std::set<std::uint32_t> seenIds, exported;
    std::size_t instances = 0;
    for (auto const& placement : placements)
    {
        if (liquidSample ? placement.FileDataId != 108104 :
            placement.FileDataId != 108106 && placement.FileDataId != 108121)
            continue; // Verified single-group sample roots only
        if (!seenIds.insert(placement.UniqueId).second)
            throw std::runtime_error("duplicate sample WMO placement ID");
        auto name = RawModelName(placement.FileDataId);
        auto bytes = SerializeSingleWmoPlacement(placement, mapId, tileX, tileY, name);
        if (exported.insert(placement.FileDataId).second)
        {
            auto root = ReadWmoRoot(ReadTerrainFile(storage, placement.FileDataId));
            if (root.GroupIds.size() != 1)
                throw std::runtime_error("sample WMO root does not have exactly one group");
            auto group = ReadTerrainFile(storage, root.GroupIds.front());
            std::uint32_t liquidType = 0;
            if (liquidSample)
            {
                WmoGroupInventory inventory;
                ReadWmoGroup(group, &inventory);
                liquidType = ResolveWmoLiquidType(root, inventory);
                auto types = ReadTerrainFile(storage, 1371380);
                Wdc5LiquidType type = ReadLiquidType(types, ReadWdc5(types), liquidType);
                std::cout << "wmo_liquid_raw=" << inventory.LiquidType << " resolved=" << liquidType
                    << " material=" << type.MaterialId << " sound_bank=" << type.SoundBank << '\n';
            }
            WriteVerificationArtifact(target / name, SerializeRawSingleWmo(root, group, liquidType), ".xxx");
        }
        dir.insert(dir.end(), bytes.begin(), bytes.end());
        ++instances;
        std::cout << "wmo_instance=" << placement.UniqueId << " file=" << placement.FileDataId
            << " flags=" << placement.Flags << " name_set=" << placement.NameSet << " scale=" << placement.Scale
            << " doodad_set=" << placement.DoodadSet << '\n';
    }
    if (instances == 0)
        throw std::runtime_error("no verified WMO sample placements in tile");
    WriteVerificationArtifact(target / "dir_bin", dir, "");
    std::cout << "wmo_sample_exported=true models=" << exported.size() << " instances=" << instances
        << " omitted=" << placements.size() - instances << " complete_vmap=false\n";
}

std::vector<std::uint8_t> ReadCollisionSource(HANDLE storage, std::uint32_t id, CollisionPlanBudget* budget)
{
    auto bytes = ReadTerrainFile(storage, id, budget ? budget->ReadLimit() : CollisionPlanBudget::MaxFile);
    if (budget)
        budget->AccountRead(bytes.size());

    return bytes;
}

ObjectTileInventory ReadTileObjectInventory(HANDLE storage, WdtTile const& tile, CollisionPlanBudget* budget = nullptr)
{
    if (!tile.Obj0Adt || !tile.Obj1Adt || tile.Obj0Adt == tile.Obj1Adt)
        throw std::runtime_error("missing or duplicate object ADT identity");

    std::size_t cap = budget ? CollisionPlanBudget::MaxPlacements : MaxTilePlacements;
    auto first = ReadObjectReferences(ReadCollisionSource(storage, tile.Obj0Adt, budget), cap);
    std::size_t firstCount = std::size_t(first.DoodadCount) + first.WmoCount;
    std::array sources{ std::move(first), ReadObjectReferences(ReadCollisionSource(storage, tile.Obj1Adt, budget),
        cap - firstCount) };
    auto inventory = BuildObjectTileInventory(sources);
    if (budget)
        budget->CheckObjects(inventory);

    return inventory;
}

void InventoryObjectTile(HANDLE storage, WdtTile const& tile)
{
    auto inventory = ReadTileObjectInventory(storage, tile);
    std::set<std::uint32_t> m2Models;
    std::map<std::uint32_t, std::size_t> wmoRoots;
    std::size_t unsupported = 0, scaled = 0;
    for (auto const& placement : inventory.M2)
        m2Models.insert(placement.FileDataId);

    for (auto const& placement : inventory.Wmo)
    {
        ++wmoRoots[placement.FileDataId];
        unsupported += (placement.Flags & ~0xC) != 0;
        scaled += (placement.Flags & 4) != 0 && placement.Scale != 1024;
    }

    bool complete = true;
    std::uint64_t groups = 0, definitions = 0;
    std::size_t readRoots = 0;
    for (auto const& [id, count] : wmoRoots)
    {
        try
        {
            auto root = ReadWmoRoot(ReadTerrainFile(storage, id));
            std::set<std::uint32_t> unique(root.GroupIds.begin(), root.GroupIds.end());
            bool refsComplete = unique.size() == root.Groups && root.GroupIds.size() == root.Groups;
            complete &= refsComplete;
            ++readRoots;
            groups += root.Groups;
            definitions += root.DoodadDefinitions;
            std::cout << "object_inventory_root=" << id << " instances=" << count
                << " groups=" << root.Groups << " group_refs=" << root.GroupIds.size()
                << " unique_refs=" << unique.size() << " lod_slots=" << root.LodGroupSlots
                << " num_lod=" << root.NumLod << " embedded_defs=" << root.DoodadDefinitions
                << " doodad_sets=" << root.DoodadSets << " root_flags=" << root.Flags
                << " mods=" << root.HasDoodadSets << " modd=" << root.HasDoodadDefinitions
                << " modi=" << root.HasDoodadFileIds << " refs_complete=" << refsComplete << '\n';
        }
        catch (std::runtime_error const& ex)
        {
            complete = false;
            std::cout << "object_inventory_root_error=" << id << " instances=" << count << " reason=" << ex.what() << '\n';
        }
    }
    std::cout << "object_inventory_complete=" << complete << " obj0=" << tile.Obj0Adt << " obj1=" << tile.Obj1Adt
        << " m2_source=" << inventory.M2Source << " m2_unique=" << inventory.M2.size()
        << " m2_duplicates=" << inventory.M2Source - inventory.M2.size() << " m2_models=" << m2Models.size()
        << " wmo_source=" << inventory.WmoSource << " wmo_unique=" << inventory.Wmo.size()
        << " wmo_duplicates=" << inventory.WmoSource - inventory.Wmo.size() << " wmo_roots=" << wmoRoots.size()
        << " readable_roots=" << readRoots << " groups=" << groups << " embedded_defs=" << definitions
        << " unsupported_placement_flags=" << unsupported << " nonunit_scaled=" << scaled << " complete_vmap=false\n";
    if (!complete)
        throw std::runtime_error("incomplete object root inventory");
}

void PrintClosureIndices(std::span<std::uint16_t const> indices)
{
    if (indices.empty())
    {
        std::cout << "none";
        return;
    }
    for (std::size_t i = 0; i < indices.size(); ++i)
        std::cout << (i ? "," : "") << indices[i];
}

void PlanTileCollision(HANDLE storage, WdtTile const& tile)
{
    CollisionPlanBudget budget;
    auto inventory = ReadTileObjectInventory(storage, tile, &budget);
    std::map<std::uint32_t, bool> models;
    std::map<std::uint32_t, std::pair<std::size_t, std::size_t>> uses;
    auto collidable = [&](std::uint32_t id)
    {
        auto found = models.find(id);
        if (found != models.end())
            return found->second;

        if (!id)
            throw std::runtime_error("zero collision source model ID");

        budget.AccountModel();
        bool collision = ReadM2Collision(ReadCollisionSource(storage, id, &budget)).Triangles != 0;
        models.emplace(id, collision);
        return collision;
    };
    std::size_t directCollision = 0;
    for (auto const& placement : inventory.M2)
    {
        directCollision += collidable(placement.FileDataId);
        ++uses[placement.FileDataId].first;
    }

    auto directModels = models.size();
    struct RootPlan
    {
        WmoEmbeddedData Data;
        std::vector<std::uint16_t> References;
        bool Candidate = true;
    };
    std::map<std::uint32_t, RootPlan> roots;
    std::size_t retainedTotal = 0, skippedTotal = 0, liquidTotal = 0, blockedTotal = 0;
    std::size_t selectedCollision = 0, blockedParents = 0, setTotal = 0;
    for (auto const& parent : inventory.Wmo)
    {
        auto [it, inserted] = roots.try_emplace(parent.FileDataId);
        RootPlan& plan = it->second;
        if (inserted)
        {
            auto raw = ReadCollisionSource(storage, parent.FileDataId, &budget);
            auto root = ReadWmoRoot(raw);
            budget.AccountRoot(root.Groups, root.DoodadDefinitions);
            if (root.DoodadSets > CollisionPlanBudget::MaxDefinitions - setTotal)
                throw std::runtime_error("collision closure set count exceeds bound");

            setTotal += root.DoodadSets;
            std::set<std::uint32_t> unique(root.GroupIds.begin(), root.GroupIds.end());
            if (!root.RootId || unique.size() != root.Groups || root.GroupIds.size() != root.Groups)
                throw std::runtime_error("incomplete collision plan WMO root");

            try
            {
                plan.Data = ReadWmoEmbeddedData(raw, true);
            }
            catch (std::runtime_error const& error)
            {
                throw std::runtime_error("collision plan root " + std::to_string(parent.FileDataId) + ": " + error.what());
            }
            for (std::size_t index = 0; index < plan.Data.Sets.size(); ++index)
            {
                auto [start, count] = plan.Data.Sets[index];
                std::cout << "collision_closure_set=" << parent.FileDataId << " index=" << index
                    << " start=" << start << " count=" << count << '\n';
            }
            std::set<std::uint16_t> references;
            std::size_t retained = 0, skipped = 0, liquid = 0, blocked = 0;
            std::uint64_t bsp = 0, candidates = 0;
            for (auto id : root.GroupIds)
            {
                WmoGroupInventory group;
                ReadWmoGroup(ReadCollisionSource(storage, id, &budget), &group);
                bool skip = ShouldSkipWmoGroup(root, group);
                bool legacyDry = !(root.Flags & 4) && !group.HasLiquid && group.LiquidType == 15;
                bool wet = group.HasLiquid || (group.LiquidType && !legacyDry);
                bool unsupported = !skip && (wet || !group.BspNodes || !group.BspTriangles ||
                    group.HasWideIndices || (group.Flags2 & 0x80));
                for (auto ref : group.DoodadIndices)
                {
                    if (ref >= plan.Data.Definitions.size())
                        throw std::runtime_error("group doodad reference outside definitions");

                    if (!skip)
                        references.insert(ref);
                }
                if (skip)
                    ++skipped;
                else
                {
                    ++retained;
                    liquid += wet;
                    blocked += unsupported;
                    bsp += group.BspTriangles;
                    candidates += group.CollisionTriangles;
                }
                std::cout << "collision_plan_group=" << id << " root=" << parent.FileDataId
                    << " skip=" << skip << " bsp=" << group.BspTriangles << " candidates=" << group.CollisionTriangles
                    << " nodes=" << group.BspNodes << " wide=" << group.HasWideIndices << " mpy2=" << group.HasWideMaterials
                    << " flags=" << group.Flags << " flags2=" << group.Flags2 << " has_liquid=" << group.HasLiquid
                    << " liquid_type=" << group.LiquidType << " legacy_dry=" << legacyDry
                    << " blocked=" << unsupported << '\n';
                std::set<std::uint16_t> uniqueRefs(group.DoodadIndices.begin(), group.DoodadIndices.end());
                std::vector<std::uint16_t> groupRefs(uniqueRefs.begin(), uniqueRefs.end());
                std::cout << "collision_closure_group=" << id << " root=" << parent.FileDataId
                    << " skip=" << skip << " raw_count=" << group.DoodadIndices.size() << " indices=";
                PrintClosureIndices(groupRefs);
                std::cout << '\n';
            }
            plan.References.assign(references.begin(), references.end());
            plan.Candidate = retained && !blocked && plan.Data.Definitions.size() == root.DoodadDefinitions;
            retainedTotal += retained;
            skippedTotal += skipped;
            liquidTotal += liquid;
            blockedTotal += blocked;
            std::cout << "collision_plan_root=" << parent.FileDataId << " groups=" << root.Groups
                << " retained=" << retained << " skipped=" << skipped << " liquid_groups=" << liquid
                << " blocked_groups=" << blocked << " bsp=" << bsp << " candidates=" << candidates
                << " declared_defs=" << root.DoodadDefinitions << " actual_defs=" << plan.Data.Definitions.size()
                << " sets=" << plan.Data.Sets.size() << " retained_refs=" << plan.References.size()
                << " dry_candidate=" << plan.Candidate << '\n';
        }

        auto selected = SelectWmoDoodads(plan.Data, parent.DoodadSet, plan.References);
        budget.AccountSelected(selected.size());
        std::set<std::uint32_t> localModels;
        std::size_t collision = 0;
        unsigned flags = 0;
        for (auto index : selected)
        {
            auto const& child = plan.Data.Definitions[index];
            flags |= child.Flags;
            localModels.insert(child.FileDataId);
            collision += collidable(child.FileDataId);
            ++uses[child.FileDataId].second;
        }
        bool blocked = !plan.Candidate || (flags & ~3U) || (parent.Flags & ~0xCU) ||
            ((parent.Flags & 4) && parent.Scale != 1024);
        blockedParents += blocked;
        selectedCollision += collision;
        std::cout << "collision_plan_parent=" << parent.UniqueId << " root=" << parent.FileDataId
            << " set=" << parent.DoodadSet << " parent_flags=" << parent.Flags << " scale=" << parent.Scale
            << " selected=" << selected.size() << " models=" << localModels.size() << " collision=" << collision
            << " empty=" << selected.size() - collision << " child_flags=" << flags << " blocked=" << blocked << '\n';
        std::cout << "collision_closure_parent=" << parent.UniqueId << " root=" << parent.FileDataId
            << " set=" << parent.DoodadSet << " indices=";
        PrintClosureIndices(selected);
        std::cout << '\n';
    }
    for (auto const& [id, collision] : models)
        std::cout << "collision_plan_model=" << id << " collision=" << collision << " direct=" << uses.at(id).first
            << " embedded=" << uses.at(id).second << '\n';

    std::cout << "collision_plan_complete=1 bytes=" << budget.Bytes << " direct=" << inventory.M2.size()
        << " direct_models=" << directModels << " direct_collision=" << directCollision
        << " direct_empty=" << inventory.M2.size() - directCollision << " parents=" << inventory.Wmo.size()
        << " roots=" << roots.size() << " groups=" << budget.Groups << " retained=" << retainedTotal
        << " skipped=" << skippedTotal << " liquid_groups=" << liquidTotal << " blocked_groups=" << blockedTotal
        << " definitions=" << budget.Definitions << " selected=" << budget.Selected
        << " selected_collision=" << selectedCollision << " selected_empty=" << budget.Selected - selectedCollision
        << " model_union=" << models.size() << " blocked_parents=" << blockedParents
        << " dry_candidate=" << (blockedParents == 0) << " complete_vmap=false\n";
}

#ifdef FOREVER_NATIVE_G3D
enum class CollisionExportMode { Dry, Fifth, Sixth };

void ExportDryCollisionTile(HANDLE storage, WdtTile const& tile, std::uint32_t map, std::uint32_t x,
    std::uint32_t y, std::uint32_t wdt, std::filesystem::path const& directory, CollisionExportMode mode)
{
    bool const second = map == 1 && x == 32 && y == 37 && wdt == 782779 && tile.RootAdt == 784900 &&
        tile.Obj0Adt == 784901 && tile.Obj1Adt == 784902;
    bool const third = map == 0 && x == 31 && y == 43 && wdt == 775971 && tile.RootAdt == 777802 &&
        tile.Obj0Adt == 777803 && tile.Obj1Adt == 777804;
    bool const fourth = map == 1 && x == 39 && y == 33 && wdt == 782779 && tile.RootAdt == 786440 &&
        tile.Obj0Adt == 786441 && tile.Obj1Adt == 786442;
    bool const fifth = map == 1 && x == 30 && y == 12 && wdt == 782779 && tile.RootAdt == 784305 &&
        tile.Obj0Adt == 784306 && tile.Obj1Adt == 784307;
    bool const sixth = map == 0 && x == 28 && y == 28 && wdt == 775971 && tile.RootAdt == 777127 &&
        tile.Obj0Adt == 777128 && tile.Obj1Adt == 777129;
    if ((mode == CollisionExportMode::Fifth && !fifth) || (mode == CollisionExportMode::Sixth && !sixth) ||
        (mode == CollisionExportMode::Dry && !second && !third && !fourth))
        throw std::runtime_error("only exact closure-verified collision tiles are permitted");

    auto base = std::filesystem::canonical("build-forever-casc/verification");
    auto target = std::filesystem::canonical(directory);
    if (target.parent_path() != base || target != std::filesystem::absolute(directory).lexically_normal() ||
        !std::filesystem::is_directory(target) || std::filesystem::is_symlink(std::filesystem::symlink_status(directory)) ||
        !std::filesystem::is_empty(target) || (fifth && target.filename() != "start-collision-1-30-12-raw") ||
        (sixth && target.filename() != "start-collision-0-28-28-raw"))
        throw std::runtime_error("collision output must be an exact new empty direct verification directory");

    struct ExpectedParent
    {
        std::uint32_t Parent, Root, Declared, Actual;
        std::vector<std::uint32_t> Groups;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> Sets;
        std::uint16_t Set;
        std::size_t Selected, Collision;
    };
    std::array<ExpectedParent, 5> const secondParents{{
        {173791, 113164, 131, 130, {113165, 113166}, {{0, 0}, {0, 103}, {103, 27}}, 2, 27, 13},
        {173792, 113174, 0, 0, {113175}, {{0, 0}}, 0, 0, 0},
        {173794, 113167, 0, 0, {113168}, {{0, 0}}, 0, 0, 0},
        {173955, 113172, 0, 0, {113173}, {{0, 0}}, 0, 0, 0},
        {340064, 113169, 74, 71, {113170, 113171}, {{0, 0}, {0, 24}, {24, 35}, {59, 12}}, 2, 35, 15}
    }};
    std::array<ExpectedParent, 2> const thirdParents{{
        {48527, 110345, 72, 72,
            {110346, 110347, 110348, 110349, 110350, 110351, 110352, 110353, 110354, 110355, 110356, 110357, 110358},
            {{0, 72}}, 0, 72, 30},
        {158740, 113862, 434, 392, {113863, 113864, 113865, 113866, 113867, 113868}, {{0, 392}}, 0, 392, 268}
    }};
    std::array<ExpectedParent, 11> const fourthParents{{
        {175999, 110985, 38, 26, {110986, 110987, 110988, 110989, 110990, 110991, 110992}, {{0, 26}}, 0, 26, 22},
        {254174, 107917, 3, 3, {107918, 107919}, {{0, 3}}, 0, 3, 3},
        {255168, 111526, 0, 0, {111527, 111528, 111529, 111530, 111531, 111532}, {{0, 0}}, 0, 0, 0},
        {274287, 112816, 18, 18, {112817, 112818, 112819}, {{0, 0}, {0, 18}}, 1, 18, 15},
        {350509, 113100, 114, 114, {113101, 113102}, {{0, 0}, {0, 41}, {41, 38}, {79, 35}}, 1, 41, 31},
        {451823, 107922, 37, 37, {107923}, {{0, 0}, {0, 37}}, 1, 37, 37},
        {451824, 107915, 0, 0, {107916}, {{0, 0}}, 0, 0, 0},
        {451825, 107915, 0, 0, {107916}, {{0, 0}}, 0, 0, 0},
        {451835, 107915, 0, 0, {107916}, {{0, 0}}, 0, 0, 0},
        {71542185, 113200, 4, 4, {113201}, {{0, 4}}, 0, 4, 0},
        {71542195, 108183, 0, 0, {108184}, {{0, 0}}, 0, 0, 0}
    }};
    std::array<ExpectedParent, 2> const fifthParents{{
        {138950, 111098, 451, 451,
            {111106,111107,111108,111109,111110,111111,111112,111113,111114,111115,111116,111117,111118},
            {{0,451}}, 0, 451, 32},
        {163142, 112832, 184, 184,
            {112833,112834,112835,112836,112837,112838,112839,112840,112841,112842,112843},
            {{0,27},{27,157}}, 1, 184, 149}
    }};
    std::array<ExpectedParent, 5> const sixthParents{{
        {85944, 110650, 179, 179, {110651,110652,110653,110654,110655},
            {{0,108},{108,67},{175,4}}, 0, 108, 17},
        {97833, 106800, 85, 85, {106801,106802}, {{0,3},{3,16},{19,17},{36,49}}, 1, 19, 6},
        {140627, 106695, 138, 118, {106696,106697}, {{0,0},{0,30},{30,34},{64,54}}, 0, 0, 0},
        {70052623, 111551, 91, 91,
            {111552,111553,111554,111555,111556,111557,111558,111559,111560,111561,111562,111563},
            {{0,91}}, 0, 91, 57},
        {70052625, 106803, 105, 105, {106804,106805,106806,106807,106808,106809},
            {{0,11},{11,47},{58,47}}, 1, 58, 24}
    }};
    std::span<ExpectedParent const> expected = sixth ? std::span<ExpectedParent const>(sixthParents) :
        fifth ? std::span<ExpectedParent const>(fifthParents) :
        fourth ? std::span<ExpectedParent const>(fourthParents) :
        third ? std::span<ExpectedParent const>(thirdParents) : std::span<ExpectedParent const>(secondParents);
    std::size_t const expectedDirectSource = sixth ? 642 : fifth ? 542 : fourth ? 574 : third ? 742 : 330;
    CollisionPlanBudget budget;
    auto inventory = ReadTileObjectInventory(storage, tile, &budget);
    if (inventory.M2Source != expectedDirectSource || inventory.M2.size() != expectedDirectSource ||
        inventory.WmoSource != expected.size() ||
        inventory.Wmo.size() != expected.size())
        throw std::runtime_error("dry tile source instance counts differ");

    std::size_t materialBytes = 0;
    if (fifth)
    {
        auto types = ReadCollisionSource(storage, 1371380, &budget);
        auto materials = ReadCollisionSource(storage, 1132538, &budget);
        auto liquid = ReadLiquidType(types, ReadWdc5(types), 13);
        auto table = ReadWdc5(materials);
        if (liquid.MaterialId != 1 || liquid.SoundBank ||
            ReadLiquidMaterialFlags(materials, table, 1) != 1 || ReadLiquidMaterialFormat(materials, table, 1))
            throw std::runtime_error("fifth WMO source material evidence differs");
        materialBytes = types.size() + materials.size();
    }
    std::map<std::string, std::vector<std::uint8_t>> artifacts;
    std::vector<std::uint8_t> dir;
    std::size_t bytes = 0;
    auto stage = [&](std::string name, std::vector<std::uint8_t> data)
    {
        bytes = AccountCollisionOutput(bytes, data.size());
        if (!artifacts.emplace(std::move(name), std::move(data)).second)
            throw std::runtime_error("duplicate staged raw model identity");
    };
    auto placement = [&](std::vector<std::uint8_t> const& data)
    {
        bytes = AccountCollisionOutput(bytes, data.size());
        dir.insert(dir.end(), data.begin(), data.end());
    };
    std::set<std::uint32_t> reserved, wmoModels;
    for (auto const& m2 : inventory.M2)
        reserved.insert(m2.UniqueId);

    for (auto const& wmo : inventory.Wmo)
    {
        if (!reserved.insert(wmo.UniqueId).second ||
            (!wmoModels.insert(wmo.FileDataId).second && !(fourth && wmo.FileDataId == 107915)))
            throw std::runtime_error("unexpected duplicate dry WMO identity");
    }
    if (fourth && wmoModels.size() != 9)
        throw std::runtime_error("fourth tile WMO model count differs");
    std::map<std::uint32_t, bool> models;
    auto collidable = [&](std::uint32_t id)
    {
        if (wmoModels.contains(id))
            throw std::runtime_error("M2/WMO model identity conflict");

        auto found = models.find(id);
        if (found != models.end())
            return found->second;

        budget.AccountModel();
        auto raw = ReadCollisionSource(storage, id, &budget);
        bool collision = ReadM2Collision(raw).Triangles != 0;
        if (collision)
            stage(RawModelName(id), SerializeRawM2(raw));

        models.emplace(id, collision);
        return collision;
    };
    std::ostringstream registry;
    registry << "{\"tile\":[" << map << ',' << x << ',' << y << "],\"reserved\":[";
    bool first = true;
    for (auto id : reserved)
    {
        registry << (first ? "" : ",") << id;
        first = false;
    }
    registry << "],\"direct\":[";
    first = true;
    std::size_t direct = 0, embedded = 0;
    for (auto const& m2 : inventory.M2)
    {
        if (!collidable(m2.FileDataId))
            continue;

        placement(SerializeSingleM2Placement(m2, map, x, y, RawModelName(m2.FileDataId)));
        registry << (first ? "" : ",") << "{\"id\":" << m2.UniqueId << ",\"model\":" << m2.FileDataId << '}';
        first = false;
        ++direct;
    }
    if (direct != (sixth ? 370 : fifth ? 434 : fourth ? 425 : third ? 685 : 282) ||
        models.size() != (sixth ? 70 : fifth ? 56 : fourth ? 159 : third ? 122 : 96))
        throw std::runtime_error("dry tile direct collision counts differ");

    registry << "],\"embedded\":[";
    first = true;
    std::uint64_t next = 0x80000000ULL;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        auto const& parent = inventory.Wmo[i];
        auto const& e = expected[i];
        if (parent.UniqueId != e.Parent || parent.FileDataId != e.Root || parent.DoodadSet != e.Set ||
            parent.Flags != 12 || parent.Scale != 1024)
            throw std::runtime_error("dry tile parent evidence differs");

        std::string name = RawModelName(e.Root);
        if (artifacts.contains(name))
        {
            // Only this exact empty embedded root may reuse a previously verified model.
            if (!fourth || e.Root != 107915 || e.Declared || e.Actual || e.Selected || e.Collision || e.Set ||
                e.Parent == 451824)
                throw std::runtime_error("unexpected repeated dry WMO model");
            placement(SerializeSingleWmoPlacement(parent, map, x, y, name));
            std::cout << "dry_export_parent=" << parent.UniqueId << " root=" << e.Root
                << " declared=0 actual=0 selected=0 collision=0 reused_model=true\n";
            continue;
        }

        auto raw = ReadCollisionSource(storage, e.Root, &budget);
        auto root = ReadWmoRoot(raw);
        budget.AccountRoot(root.Groups, root.DoodadDefinitions);
        bool const fifthWetRoot = fifth && e.Root == 111098;
        if (root.GroupIds != e.Groups || root.Groups != e.Groups.size() || root.DoodadDefinitions != e.Declared ||
            (fifth && root.Flags != (fifthWetRoot ? 0 : 5)) || (sixth && root.Flags != 5))
            throw std::runtime_error("dry tile root evidence differs");

        auto data = ReadWmoEmbeddedData(raw, e.Actual != e.Declared);
        if (data.Definitions.size() != e.Actual || data.Sets != e.Sets)
            throw std::runtime_error("dry tile definition/set evidence differs");

        std::vector<std::vector<std::uint8_t>> groupData;
        std::vector<WmoRawGroupInput> groups;
        std::set<std::uint16_t> refs, setUnion;
        for (auto const& [start, count] : data.Sets)
            for (std::uint32_t n = start; n < start + count; ++n)
                setUnion.insert(static_cast<std::uint16_t>(n));

        for (auto id : root.GroupIds)
        {
            groupData.push_back(ReadCollisionSource(storage, id, &budget));
            WmoGroupInventory group;
            ReadWmoGroup(groupData.back(), &group);
            bool legacyDry = !(root.Flags & 4) && !group.HasLiquid && group.LiquidType == 15;
            auto liquidType = fifthWetRoot ? VerifyFifthWmoLiquidGroup(root, id, group) : 0;
            if (ShouldSkipWmoGroup(root, group) || group.Flags2 || group.HasWideIndices || group.HasWideMaterials ||
                (!liquidType && (group.HasLiquid || (group.LiquidType && !legacyDry))) ||
                !group.BspNodes || !group.BspTriangles)
                throw std::runtime_error("dry tile group geometry/flags differ");

            for (auto ref : group.DoodadIndices)
            {
                if (ref >= e.Actual)
                    throw std::runtime_error("dry tile reference exceeds actual definitions");

                refs.insert(ref);
            }
            groups.push_back({groupData.back(), liquidType});
        }
        if (refs.size() != e.Actual || refs != setUnion)
            throw std::runtime_error("dry tile reference closure differs");

        std::vector<std::uint16_t> references(refs.begin(), refs.end());
        auto selected = SelectWmoDoodads(data, parent.DoodadSet, references);
        budget.AccountSelected(selected.size());
        if (selected.size() != e.Selected)
            throw std::runtime_error("dry tile selected count differs");

        auto [start, count] = e.Sets[e.Set];
        if (fifth)
        {
            // Fifth root 112832 uses global set 0 PLUS set 1. Both sets are contiguous and proven above.
            start = 0;
            count = e.Actual;
        }
        if (sixth)
        {
            // Exact sixth parent sets above are either empty or a contiguous union beginning at zero.
            // Root 106695's declared shortfall is not synthesized; its selected set is empty.
            start = 0;
            count = static_cast<std::uint32_t>(e.Selected);
        }
        if (count != selected.size())
            throw std::runtime_error("dry tile selected set range differs");

        std::size_t countCollision = 0;
        for (std::size_t j = 0; j < selected.size(); ++j)
        {
            auto index = selected[j];
            auto const& child = data.Definitions[index];
            if (index != start + j || child.Flags)
                throw std::runtime_error("dry tile selected index/flags differ");

            if (!collidable(child.FileDataId))
                continue;

            auto id = AllocateLocalCollisionId(reserved, next);
            auto transform = ComputeEmbeddedM2Transform(parent, child);
            placement(SerializeEmbeddedM2Placement(transform, id, map, x, y, RawModelName(child.FileDataId)));
            registry << (first ? "" : ",") << "{\"parent\":" << parent.UniqueId << ",\"index\":" << index
                << ",\"id\":" << id << ",\"model\":" << child.FileDataId << '}';
            first = false;
            ++countCollision;
        }
        if (countCollision != e.Collision)
            throw std::runtime_error("dry tile embedded collision counts differ");

        embedded += countCollision;
        stage(name, SerializeRawWmo(root, groups, true, false, fifthWetRoot));
        placement(SerializeSingleWmoPlacement(parent, map, x, y, name));
        std::cout << "dry_export_parent=" << parent.UniqueId << " root=" << e.Root
            << " declared=" << e.Declared << " actual=" << e.Actual << " selected=" << selected.size()
            << " collision=" << countCollision << '\n';
    }
    registry << "]}\n";
    if (embedded != (sixth ? 104 : fifth ? 181 : fourth ? 108 : third ? 298 : 28) ||
        budget.Selected != (sixth ? 276 : fifth ? 635 : fourth ? 129 : third ? 464 : 62) ||
        models.size() != (sixth ? 102 : fifth ? 122 : fourth ? 201 : third ? 183 : 126) ||
        budget.Groups != (sixth ? 27 : (fifth || fourth) ? 24 : third ? 19 : 7) ||
        (fourth && budget.Bytes != 4325962) || (fifth && budget.Bytes - materialBytes != 2856224) ||
        (sixth && budget.Bytes != 2705782))
        throw std::runtime_error("dry tile complete coverage differs");

    // Every source and serialized artifact has been checked before the first write.
    auto registryText = registry.str();
    bytes = AccountCollisionOutput(bytes, registryText.size());
    if (std::filesystem::space(target).available < (1ULL << 30) + bytes)
        throw std::runtime_error("dry tile output would violate disk reserve");

    for (auto const& [name, data] : artifacts)
        WriteVerificationArtifact(target / name, data, ".xxx");

    WriteVerificationArtifact(target / "dir_bin", dir, "");
    auto json = std::span<std::uint8_t const>(reinterpret_cast<std::uint8_t const*>(registryText.data()), registryText.size());
    WriteVerificationArtifact(target / "registry.json", json, ".json");
    std::cout << (sixth ? "sixth_collision_exported=true direct=" :
        fifth ? "fifth_collision_exported=true direct=" : "dry_collision_exported=true direct=") << direct
        << " wmo=" << expected.size()
        << " embedded=" << embedded << " instances=" << direct + expected.size() + embedded
        << " models=" << artifacts.size() << " bytes=" << bytes << " source_bytes=" << budget.Bytes
        << " complete_native_vmap=false\n";
}
#endif

void InventoryWmoTile(HANDLE storage, WdtTile const& tile)
{
    std::set<std::uint32_t> roots;
    std::size_t instances = 0;
    bool complete = true;
    for (auto id : {tile.Obj0Adt, tile.Obj1Adt})
    {
        if (!id)
            continue;

        auto refs = ReadObjectReferences(ReadTerrainFile(storage, id));
        if (refs.LegacyNameCount)
            throw std::runtime_error("unsupported object name reference in tile");

        instances += refs.WmoCount;
        roots.insert(refs.WmoIds.begin(), refs.WmoIds.end());
    }

    std::uint64_t totalDeclared = 0, totalRead = 0, totalCollision = 0, totalBsp = 0;
    for (auto rootId : roots)
    {
        try
        {
            auto root = ReadWmoRoot(ReadTerrainFile(storage, rootId));
            totalDeclared += root.Groups;
            std::set<std::uint32_t> groups(root.GroupIds.begin(), root.GroupIds.end());
            std::uint64_t count = 0, triangles = 0, collision = 0, bsp = 0, vertices = 0, doodads = 0;
            std::uint64_t liquidChunks = 0, liquidTypes = 0, wide = 0, skip = 0, empty = 0;
            std::uint64_t mpy2 = 0, bspNodes = 0, uniqueBsp = 0, noBsp = 0;
            for (auto groupId : groups)
            {
                try
                {
                    WmoGroupInventory details;
                    auto geometry = ReadWmoGroup(ReadTerrainFile(storage, groupId), &details);
                    ++count;
                    vertices += geometry.Vertices;
                    triangles += geometry.Triangles;
                    collision += details.CollisionTriangles;
                    bsp += geometry.BspReferences;
                    doodads += details.DoodadReferences;
                    liquidChunks += details.HasLiquid;
                    liquidTypes += details.LiquidType != 0;
                    wide += details.HasWideIndices;
                    mpy2 += details.HasWideMaterials;
                    bspNodes += details.BspNodes;
                    uniqueBsp += details.BspTriangles;
                    noBsp += details.BspNodes == 0;
                    skip += (details.Flags & (0x80 | 0x4000000)) != 0;
                    empty += geometry.Triangles == 0;
                }
                catch (std::runtime_error const& error)
                {
                    std::cout << "wmo_group_error=" << groupId << " root=" << rootId
                        << " reason=" << error.what() << '\n';
                }
            }

            complete &= count == root.Groups;
            totalRead += count;
            totalCollision += collision;
            totalBsp += uniqueBsp;
            std::cout << "wmo_inventory_root=" << rootId << " root_id=" << root.RootId << " flags=" << root.Flags
                << " declared=" << root.Groups << " readable=" << count << " lod_slots=" << root.LodGroupSlots
                << " num_lod=" << root.NumLod
                << " zero_refs=" << root.Groups - root.GroupIds.size()
                << " duplicate_refs=" << root.GroupIds.size() - groups.size() << " vertices=" << vertices
                << " triangles=" << triangles << " collision_candidates=" << collision << " bsp_refs=" << bsp
                << " wide_index_groups=" << wide << " mpy2_groups=" << mpy2 << " bsp_nodes=" << bspNodes
                << " unique_bsp_triangles=" << uniqueBsp << " no_bsp_nodes_groups=" << noBsp
                << " empty_groups=" << empty << " skip_flag_groups=" << skip
                << " mliq_groups=" << liquidChunks << " liquid_type_groups=" << liquidTypes
                << " doodad_refs=" << doodads << " root_doodad_defs=" << root.DoodadDefinitions
                << " root_doodad_sets=" << root.DoodadSets << " MODS=" << root.HasDoodadSets
                << " MODD=" << root.HasDoodadDefinitions << " MODI=" << root.HasDoodadFileIds << '\n';
        }
        catch (std::runtime_error const& error)
        {
            complete = false;
            std::cout << "wmo_root_error=" << rootId << " reason=" << error.what() << '\n';
        }
    }

    std::cout << "wmo_inventory_complete=" << complete << " instances=" << instances << " roots=" << roots.size()
        << " declared_groups=" << totalDeclared << " readable_groups=" << totalRead
        << " collision_candidates=" << totalCollision << " unique_bsp_triangles=" << totalBsp
        << " complete_vmap=false\n";
    if (!complete)
        throw std::runtime_error("incomplete WMO inventory");
}

void InventoryWmoDoodads(HANDLE storage, WdtTile const& tile)
{
    std::vector<WmoPlacement> placements;
    for (auto id : {tile.Obj0Adt, tile.Obj1Adt})
    {
        if (!id)
            continue;
        auto refs = ReadObjectReferences(ReadTerrainFile(storage, id));
        if (refs.LegacyNameCount || refs.WmoPlacements.size() != refs.WmoCount)
            throw std::runtime_error("unsupported WMO name reference");
        placements.insert(placements.end(), refs.WmoPlacements.begin(), refs.WmoPlacements.end());
    }

    std::map<std::uint32_t, bool> models;
    std::size_t totalSelected = 0, totalCollision = 0, totalEmpty = 0, successful = 0;
    for (auto const& placement : placements)
    {
        try
        {
            auto bytes = ReadTerrainFile(storage, placement.FileDataId);
            auto root = ReadWmoRoot(bytes);
            auto embedded = ReadWmoEmbeddedData(bytes);
            if (root.GroupIds.size() != root.Groups)
                throw std::runtime_error("missing base WMO groups");
            std::vector<std::uint16_t> references;
            std::size_t skipped = 0;
            if (!embedded.Definitions.empty())
            {
                for (auto groupId : root.GroupIds)
                {
                    WmoGroupInventory info;
                    ReadWmoGroup(ReadTerrainFile(storage, groupId), &info);
                    for (auto ref : info.DoodadIndices)
                    {
                        if (ref >= embedded.Definitions.size())
                            throw std::runtime_error("doodad reference outside definitions");
                        if (info.Flags & (0x80 | 0x4000000))
                            ++skipped;
                        else
                            references.push_back(ref);
                    }
                }
            }
            auto selected = SelectWmoDoodads(embedded, placement.DoodadSet, references);
            std::set<std::uint32_t> localModels;
            std::size_t collision = 0, noCollision = 0, flagged = 0;
            for (auto index : selected)
            {
                auto const& definition = embedded.Definitions[index];
                auto modelId = definition.FileDataId;
                if (!modelId)
                    throw std::runtime_error("selected embedded WMO model has zero FileDataID");
                auto found = models.find(modelId);
                if (found == models.end())
                {
                    try
                    {
                        bool hasCollision = ReadM2Collision(ReadTerrainFile(storage, modelId)).Triangles != 0;
                        found = models.emplace(modelId, hasCollision).first;
                    }
                    catch (std::runtime_error const& error)
                    {
                        throw std::runtime_error("embedded M2 FileDataID " + std::to_string(modelId) + ": " +
                            error.what());
                    }
                }
                localModels.insert(modelId);
                flagged += definition.Flags != 0;
                if (found->second)
                    ++collision;
                else
                    ++noCollision;
            }
            ++successful;
            totalSelected += selected.size();
            totalCollision += collision;
            totalEmpty += noCollision;
            std::cout << "embedded_root=" << placement.FileDataId << " instance=" << placement.UniqueId
                << " set=" << placement.DoodadSet << " declared_defs=" << root.DoodadDefinitions
                << " definitions=" << embedded.Definitions.size()
                << " sets=" << embedded.Sets.size() << " references=" << references.size()
                << " skipped_refs=" << skipped << " selected=" << selected.size() << " models=" << localModels.size()
                << " collidable_instances=" << collision << " collision_free_instances=" << noCollision
                << " flagged_defs=" << flagged << '\n';
        }
        catch (std::runtime_error const& error)
        {
            std::cout << "embedded_root_error=" << placement.FileDataId << " reason=" << error.what() << '\n';
        }
    }
    std::cout << "embedded_inventory_complete=" << (successful == placements.size()) << " roots=" << successful
        << " selected=" << totalSelected << " unique_models=" << models.size() << " collision_instances="
        << totalCollision << " collision_free_instances=" << totalEmpty << " complete_vmap=false\n";
    if (successful != placements.size())
        throw std::runtime_error("incomplete WMO embedded model inventory");
}

#ifdef FOREVER_NATIVE_G3D
void ExportEmbeddedM2Sample(HANDLE storage, WdtTile const& tile, std::filesystem::path const& directory,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, bool includeParent = false,
    std::uint32_t sampleFile = 107202)
{
    struct Sample { std::uint32_t file, instance, groups, selected, collidable; };
    constexpr std::array samples{Sample{107202, 10228, 1, 2, 2}, Sample{110750, 71448, 10, 87, 64},
        Sample{111538, 71446, 12, 122, 76}, Sample{7556033, 10286, 12, 150, 80},
        Sample{7962574, 10047, 289, 6069, 3785}};
    auto sample = std::find_if(samples.begin(), samples.end(), [sampleFile](Sample const& entry)
        { return entry.file == sampleFile; });
    if (sample == samples.end())
        throw std::runtime_error("unsupported embedded WMO sample root");
    auto base = std::filesystem::canonical("build-forever-casc/verification");
    auto target = std::filesystem::canonical(directory);
    auto relative = std::filesystem::relative(target, base);
    if (relative.empty() || relative == "." || *relative.begin() == ".." ||
        !std::filesystem::is_directory(target) || !std::filesystem::is_empty(target))
        throw std::runtime_error("embedded M2 output must be an empty verification subdirectory");

    std::set<std::uint32_t> occupied;
    std::optional<WmoPlacement> parent;
    for (auto id : {tile.Obj0Adt, tile.Obj1Adt})
    {
        if (!id)
            continue;
        auto refs = ReadObjectReferences(ReadTerrainFile(storage, id));
        if (refs.LegacyNameCount || refs.WmoPlacements.size() != refs.WmoCount ||
            refs.M2Placements.size() != refs.DoodadCount)
            throw std::runtime_error("unsupported object name reference");
        for (auto const& m2 : refs.M2Placements)
            occupied.insert(m2.UniqueId);
        for (auto const& wmo : refs.WmoPlacements)
        {
            occupied.insert(wmo.UniqueId);
            if (wmo.FileDataId == sample->file && wmo.UniqueId == sample->instance)
            {
                if (parent)
                    throw std::runtime_error("duplicate sample parent");
                parent = wmo;
            }
        }
    }
    if (!parent)
        throw std::runtime_error("sample WMO parent not found");

    auto rootData = ReadTerrainFile(storage, parent->FileDataId);
    auto root = ReadWmoRoot(rootData);
    auto data = ReadWmoEmbeddedData(rootData);
    if (root.GroupIds.size() != sample->groups || root.Groups != sample->groups)
        throw std::runtime_error("unexpected sample base group count");
    bool complexSample = sampleFile == 7962574;
    std::vector<std::vector<std::uint8_t>> groupData;
    std::vector<std::uint32_t> groupLiquids;
    std::vector<std::uint16_t> references;
    std::size_t skipped = 0, wetGroups = 0;
    std::uint64_t totalVertices = 0, totalTriangles = 0;
    for (auto groupId : root.GroupIds)
    {
        groupData.push_back(ReadTerrainFile(storage, groupId));
        WmoGroupInventory info;
        auto geometry = ReadWmoGroup(groupData.back(), &info);
        if (ShouldSkipWmoGroup(root, info))
        {
            if (!complexSample)
                throw std::runtime_error("sample WMO group is excluded");
            ++skipped;
            groupLiquids.push_back(0);
            continue;
        }
        totalVertices += geometry.Vertices;
        totalTriangles += info.BspTriangles;
        references.insert(references.end(), info.DoodadIndices.begin(), info.DoodadIndices.end());
        std::uint32_t liquidType = 0;
        if (complexSample && (info.HasLiquid || info.LiquidType))
        {
            liquidType = ResolveWmoLiquidType(root, info);
            auto types = ReadTerrainFile(storage, 1371380);
            auto materials = ReadTerrainFile(storage, 1132538);
            auto material = ReadLiquidType(types, ReadWdc5(types), liquidType).MaterialId;
            auto flags = ReadLiquidMaterialFlags(materials, ReadWdc5(materials), material);
            bool expected = (groupId == 7964807 && liquidType == 13 && info.LiquidHeights == 36 &&
                info.LiquidTilesX == 5 && info.LiquidTilesY == 5) ||
                (groupId == 7964878 && liquidType == 1344 && info.LiquidHeights == 14014 &&
                info.LiquidTilesX == 97 && info.LiquidTilesY == 142);
            if (!expected || flags != 1)
                throw std::runtime_error("unexpected complex sample liquid evidence");
            ++wetGroups;
            std::cout << "complex_export_liquid=" << groupId << " type=" << liquidType
                << " heights=" << info.LiquidHeights << " wet_tiles=" << info.WetTiles << '\n';
        }
        groupLiquids.push_back(liquidType);
        if (!complexSample)
            std::cout << "sample_group=" << groupId << " group_id=" << info.GroupId
                << " raw_group_liquid=" << info.LiquidType << '\n';
    }
    if (complexSample && (skipped != 16 || wetGroups != 2 || totalVertices != 864177 || totalTriangles != 955905))
        throw std::runtime_error("complex sample group counts differ from verification evidence");
    auto selected = SelectWmoDoodads(data, parent->DoodadSet, references);
    if (selected.size() != sample->selected)
        throw std::runtime_error("unexpected sample embedded instance count");
    std::uint32_t flagMask = 0;
    for (auto index : selected)
        flagMask |= data.Definitions[index].Flags;
    std::cout << "embedded_definition_flag_mask=" << flagMask << " parent=" << parent->UniqueId << '\n';
    if (flagMask & ~(sampleFile == 7962574 ? 0x33U : sampleFile == 7556033 ? 0x13U : 0x3U))
        throw std::runtime_error("unverified embedded definition flags");

    std::vector<std::uint8_t> dir;
    std::map<std::uint32_t, bool> models;
    std::size_t modelCount = 0, collisionInstances = 0;
    for (auto index : selected)
    {
        auto const& definition = data.Definitions[index];
        auto id = definition.FileDataId;
        auto name = RawModelName(id);
        auto found = models.find(id);
        if (found == models.end())
        {
            auto model = ReadTerrainFile(storage, id);
            bool collidable = ReadM2Collision(model).Triangles != 0;
            found = models.emplace(id, collidable).first;
            if (collidable)
            {
                WriteVerificationArtifact(target / name, SerializeRawM2(model), ".xxx");
                ++modelCount;
            }
        }
        if (!found->second)
            continue;
        auto transform = ComputeEmbeddedM2Transform(*parent, definition);
        std::uint32_t uniqueId = 0x80000000U + index;
        if (!occupied.insert(uniqueId).second)
            throw std::runtime_error("sample embedded unique ID collision");
        auto bytes = SerializeEmbeddedM2Placement(transform, uniqueId, mapId, tileX, tileY, name);
        dir.insert(dir.end(), bytes.begin(), bytes.end());
        ++collisionInstances;
        if (sample->groups == 1)
            std::cout << "embedded_sample_index=" << index << " source_model=" << id
                << " synthetic_id=" << uniqueId << " position=" << transform.Position[0] << ','
                << transform.Position[1] << ',' << transform.Position[2] << " rotation=" << transform.Rotation[0]
                << ',' << transform.Rotation[1] << ',' << transform.Rotation[2] << " scale=" << transform.Scale << '\n';
    }
    if (collisionInstances != sample->collidable)
        throw std::runtime_error("unexpected collision sample instance count");
    if (includeParent)
    {
        if (models.contains(parent->FileDataId))
            throw std::runtime_error("WMO parent model ID conflicts with child M2");
        auto name = RawModelName(parent->FileDataId);
        auto bytes = SerializeSingleWmoPlacement(*parent, mapId, tileX, tileY, name);
        std::vector<WmoRawGroupInput> inputs;
        for (std::size_t i = 0; i < groupData.size(); ++i)
            inputs.push_back({groupData[i], groupLiquids[i]});
        WriteVerificationArtifact(target / name, SerializeRawWmo(root, inputs, true, complexSample), ".xxx");
        dir.insert(dir.end(), bytes.begin(), bytes.end());
        std::cout << "combined_wmo=" << parent->FileDataId << " root_flags=" << root.Flags
            << " groups=" << root.Groups << " parent=" << parent->UniqueId << '\n';
    }
    WriteVerificationArtifact(target / "dir_bin", dir, "");
    std::cout << "embedded_sample_exported=true parent=" << parent->UniqueId << " selected=" << selected.size()
        << " collision_instances=" << collisionInstances
        << " no_collision_instances=" << selected.size() - collisionInstances
        << " models=" << modelCount << " parent_geometry_omitted=" << !includeParent << " complete_vmap=false\n";
}
#endif

void InventorySixthWmoBounds(HANDLE storage, WdtTile const& tile)
{
    CollisionPlanBudget budget;
    auto objects = ReadTileObjectInventory(storage, tile, &budget);
    std::map<std::uint32_t, std::uint32_t> const expectedParents{
        {85944,110650}, {97833,106800}, {140627,106695}, {70052623,111551}, {70052625,106803}};
    if (objects.Wmo.size() != expectedParents.size() || objects.M2.size() != 642)
        throw std::runtime_error("sixth tile source placements differ");

    auto vector = [](std::array<float, 3> const& v) {
        return std::to_string(v[0]) + ',' + std::to_string(v[1]) + ',' + std::to_string(v[2]);
    };
    auto internal = [](std::array<float, 3> const& v) { return std::array{v[2], v[0], v[1]}; };
    auto bounds = [](std::array<float, 3> const& lo, std::array<float, 3> const& hi)
    {
        for (std::size_t i = 0; i < lo.size(); ++i)
            if (!std::isfinite(lo[i]) || !std::isfinite(hi[i]) || lo[i] > hi[i])
                throw std::runtime_error("invalid sixth WMO bounds");
    };
    std::set<std::uint32_t> seenParents, seenGroups;
    for (auto const& parent : objects.Wmo)
    {
        auto e = expectedParents.find(parent.UniqueId);
        if (e == expectedParents.end() || e->second != parent.FileDataId ||
            !seenParents.insert(parent.UniqueId).second || parent.Flags != 12 || parent.Scale != 1024)
            throw std::runtime_error("unexpected sixth WMO parent placement");
        bounds(parent.Lower, parent.Upper);
        auto root = ReadWmoRoot(ReadCollisionSource(storage, parent.FileDataId, &budget));
        budget.AccountRoot(root.Groups, root.DoodadDefinitions);
        if (!root.RootId || root.GroupIds.size() != root.Groups)
            throw std::runtime_error("incomplete sixth WMO root");
        std::cout << "sixth_wmo_parent=" << parent.UniqueId << " root=" << parent.FileDataId
            << " root_id=" << root.RootId << " root_flags=" << root.Flags << " group_count=" << root.Groups
            << " declared_defs=" << root.DoodadDefinitions << " set=" << parent.DoodadSet
            << " flags=" << parent.Flags << " scale=" << parent.Scale << " position=" << vector(internal(parent.Position))
            << " rotation=" << vector(parent.Rotation) << " lower=" << vector(internal(parent.Lower))
            << " upper=" << vector(internal(parent.Upper)) << '\n';
        for (auto id : root.GroupIds)
        {
            if (!seenGroups.insert(id).second)
                throw std::runtime_error("duplicate sixth WMO group identity");
            WmoGroupInventory group;
            auto geometry = ReadWmoGroup(ReadCollisionSource(storage, id, &budget), &group);
            bounds(group.Lower, group.Upper);
            std::cout << "sixth_wmo_group=" << id << " root=" << parent.FileDataId << " parent=" << parent.UniqueId
                << " group_id=" << group.GroupId << " flags=" << group.Flags << " flags2=" << group.Flags2
                << " skipped=" << ShouldSkipWmoGroup(root, group) << " has_liquid=" << group.HasLiquid
                << " vertices=" << geometry.Vertices << " bsp=" << group.BspTriangles
                << " lower=" << vector(group.Lower) << " upper=" << vector(group.Upper) << '\n';
        }
    }
    if (seenGroups.size() != 27)
        throw std::runtime_error("sixth WMO group inventory differs");
    std::cout << "sixth_wmo_bounds_inventory=1 parents=" << seenParents.size() << " groups=" << seenGroups.size()
        << " source_bytes=" << budget.Bytes << " complete_vmap=false not_entry_authorization=true\n";
}

void InventoryFifthWmoLiquid(HANDLE storage, WdtTile const& tile)
{
    CollisionPlanBudget budget;
    auto objects = ReadTileObjectInventory(storage, tile, &budget);
    auto parent = std::find_if(objects.Wmo.begin(), objects.Wmo.end(), [](WmoPlacement const& p)
        { return p.FileDataId == 111098 && p.UniqueId == 138950; });
    if (objects.Wmo.size() != 2 || parent == objects.Wmo.end() || parent->DoodadSet != 0)
        throw std::runtime_error("unexpected fifth tile WMO placement");
    auto bytes = ReadCollisionSource(storage, parent->FileDataId, &budget);
    auto root = ReadWmoRoot(bytes);
    auto embedded = ReadWmoEmbeddedData(bytes);
    budget.AccountRoot(root.GroupIds.size(), embedded.Definitions.size());
    if (root.Flags || root.Groups != 13 || root.GroupIds.size() != 13 ||
        root.DoodadDefinitions != 451 || embedded.Definitions.size() != 451)
        throw std::runtime_error("unexpected fifth tile WMO root");

    auto types = ReadCollisionSource(storage, 1371380, &budget);
    auto materials = ReadCollisionSource(storage, 1132538, &budget);
    auto typeTable = ReadWdc5(types);
    auto materialTable = ReadWdc5(materials);
    std::set<std::uint32_t> expectedWet{111107, 111108, 111109, 111112};
    std::set<std::uint32_t> seen;
    std::vector<std::uint16_t> references;
    std::size_t resolved = 0;
    for (auto groupId : root.GroupIds)
    {
        if (groupId < 111106 || groupId > 111118 || !seen.insert(groupId).second)
            throw std::runtime_error("unexpected fifth tile WMO group ID");
        WmoGroupInventory group;
        ReadWmoGroup(ReadCollisionSource(storage, groupId, &budget), &group);
        if (ShouldSkipWmoGroup(root, group) || group.LiquidType != 15 ||
            group.HasLiquid != expectedWet.contains(groupId))
            throw std::runtime_error("unexpected fifth tile WMO group semantics");
        references.insert(references.end(), group.DoodadIndices.begin(), group.DoodadIndices.end());
        if (!group.HasLiquid)
            continue;
        std::cout << "legacy_wmo_liquid_group=" << groupId << " root=111098 parent=138950 root_flags=" << root.Flags
            << " group_flags=" << group.Flags << " raw=" << group.LiquidType << " dimensions="
            << group.LiquidTilesX << 'x' << group.LiquidTilesY << " heights=" << group.LiquidHeights
            << " wet_tiles=" << group.WetTiles << " high_flags=" << unsigned(group.LiquidTileHighFlags)
            << " codes=";
        for (std::size_t code = 0; code < group.LiquidTileCodes.size(); ++code)
            std::cout << (code ? "," : "") << group.LiquidTileCodes[code];
        if (auto type = InferLegacyWmoLiquidType(root, group))
        {
            auto record = ReadLiquidType(types, typeTable, *type);
            std::cout << " candidate_type=" << *type << " material=" << record.MaterialId
                << " sound_bank=" << record.SoundBank
                << " material_flags=" << ReadLiquidMaterialFlags(materials, materialTable, record.MaterialId)
                << " LVF=" << ReadLiquidMaterialFormat(materials, materialTable, record.MaterialId);
            ++resolved;
        }
        else
            std::cout << " candidate_type=unresolved";
        std::cout << '\n' << "legacy_wmo_liquid_hash=" << groupId
            << " fingerprint=" << group.LiquidGridFingerprint << '\n';
    }
    auto selected = SelectWmoDoodads(embedded, parent->DoodadSet, references);
    if (selected.size() != 451)
        throw std::runtime_error("fifth WMO retained references do not cover actual definitions");
    std::cout << "legacy_wmo_liquid_inventory=1 wet_groups=4 uniform_candidates=" << resolved
        << " selected_defs=" << selected.size() << " source_bytes=" << budget.Bytes
        << " complete_vmap=false not_entry_authorization=true\n";
}

void InventoryComplexWmo(HANDLE storage, WdtTile const& tile)
{
    std::optional<WmoPlacement> placement;
    for (auto id : {tile.Obj0Adt, tile.Obj1Adt})
    {
        if (!id)
            continue;
        auto refs = ReadObjectReferences(ReadTerrainFile(storage, id));
        for (auto const& wmo : refs.WmoPlacements)
            if (wmo.FileDataId == 7962574 && wmo.UniqueId == 10047)
            {
                if (placement)
                    throw std::runtime_error("duplicate complex sample WMO");
                placement = wmo;
            }
    }
    if (!placement)
        throw std::runtime_error("complex sample WMO not found");
    auto bytes = ReadTerrainFile(storage, placement->FileDataId);
    auto root = ReadWmoRoot(bytes);
    auto embedded = ReadWmoEmbeddedData(bytes);
    auto liquidTypes = ReadTerrainFile(storage, 1371380);
    auto materials = ReadTerrainFile(storage, 1132538);
    auto typeTable = ReadWdc5(liquidTypes);
    auto materialTable = ReadWdc5(materials);
    std::vector<WmoGroupInventory> groups;
    std::vector<std::uint16_t> references;
    std::size_t skipped = 0, flagSkipped = 0, namedSkipped = 0, splits = 0, visualLiquids = 0, actualLiquids = 0;
    std::uint64_t vertices = 0, triangles = 0;
    if (root.GroupIds.size() != root.Groups)
        throw std::runtime_error("missing actual complex root groups");
    for (auto groupId : root.GroupIds)
    {
        WmoGroupInventory info;
        auto geometry = ReadWmoGroup(ReadTerrainFile(storage, groupId), &info);
        groups.push_back(info);
        bool skip = ShouldSkipWmoGroup(root, info);
        for (auto index : info.DoodadIndices)
        {
            if (index >= embedded.Definitions.size())
                throw std::runtime_error("complex sample reference outside actual MODD");
            if (!skip)
                references.push_back(index);
        }
        if (skip)
        {
            ++skipped;
            if (info.Flags & (0x80 | 0x4000000))
                ++flagSkipped;
            else
                ++namedSkipped;
            continue;
        }
        vertices += geometry.Vertices;
        triangles += info.BspTriangles;
        if (info.LiquidType || info.HasLiquid)
        {
            auto type = ResolveWmoLiquidType(root, info);
            auto material = ReadLiquidType(liquidTypes, typeTable, type).MaterialId;
            auto flags = ReadLiquidMaterialFlags(materials, materialTable, material);
            auto format = ReadLiquidMaterialFormat(materials, materialTable, material);
            visualLiquids += (flags & 2) != 0;
            actualLiquids += (flags & 2) == 0;
            std::cout << "complex_liquid_group=" << groupId << " raw=" << info.LiquidType << " type=" << type
                << " material=" << material << " material_flags=" << flags << " LVF=" << format
                << " dimensions=" << info.LiquidTilesX << 'x' << info.LiquidTilesY << " heights=" << info.LiquidHeights
                << " wet_tiles=" << info.WetTiles << '\n';
        }
    }
    for (std::size_t i = 0; i < groups.size(); ++i)
    {
        auto const& group = groups[i];
        if (ShouldSkipWmoGroup(root, group) || !(group.Flags2 & 0x80))
            continue;
        if (group.ParentGroup >= groups.size() || group.ParentGroup == i)
            throw std::runtime_error("invalid split group parent index " + std::to_string(i));
        auto const& parent = groups[group.ParentGroup];
        if (parent.Flags2 & 0x80)
            throw std::runtime_error("unsupported nested split group parent index " + std::to_string(i));
        ++splits;
        std::cout << "complex_split_group=" << i << " original_id=" << group.GroupId
            << " parent_index=" << group.ParentGroup << " inherited_id=" << parent.GroupId << '\n';
    }
    auto selected = SelectWmoDoodads(embedded, placement->DoodadSet, references);
    std::uint32_t flagMask = 0;
    std::size_t collision = 0;
    std::map<std::uint32_t, bool> models;
    for (auto index : selected)
    {
        auto const& child = embedded.Definitions[index];
        flagMask |= child.Flags;
        auto found = models.find(child.FileDataId);
        if (found == models.end())
        {
            bool hasCollision = ReadM2Collision(ReadTerrainFile(storage, child.FileDataId)).Triangles != 0;
            found = models.emplace(child.FileDataId, hasCollision).first;
        }
        collision += found->second;
    }
    std::cout << "complex_inventory_complete=true root=" << placement->FileDataId << " parent=" << placement->UniqueId
        << " parent_flags=" << placement->Flags << " parent_scale=" << placement->Scale << " base_groups="
            << root.Groups
        << " skipped=" << skipped << " flag_skipped=" << flagSkipped << " named_skipped=" << namedSkipped
        << " split_children=" << splits << " vertices=" << vertices << " collision_triangles=" << triangles
        << " liquid_groups=" << actualLiquids << " visual_liquid_groups=" << visualLiquids
        << " selected_embedded=" << selected.size() << " model_count=" << models.size()
        << " collidable=" << collision << " collision_free=" << selected.size() - collision
        << " embedded_flag_mask=" << flagMask << " complete_vmap=false\n";
}

void ProbeCollision(HANDLE storage, WdtTile const& tile, std::filesystem::path const& output,
    std::filesystem::path const& placementOutput, std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY)
{
    bool exported = false;
    bool placementExported = false;
    for (std::uint32_t objId : {tile.Obj0Adt, tile.Obj1Adt})
    {
        if (!objId)
            continue;

        ObjectReferences refs = ReadObjectReferences(ReadTerrainFile(storage, objId));
        std::cout << "objectAdt=" << objId << " m2Placements=" << refs.DoodadCount
            << " wmoPlacements=" << refs.WmoCount << " uniqueM2=" << refs.M2Ids.size()
            << " uniqueWmo=" << refs.WmoIds.size() << " legacyNameRefs=" << refs.LegacyNameCount << '\n';
        bool foundM2 = false;
        std::size_t checkedM2 = 0;
        for (auto id : refs.M2Ids)
        {
            if (++checkedM2 > 12)
                break;

            try
            {
                std::vector<std::uint8_t> modelData = ReadTerrainFile(storage, id);
                CollisionGeometry model = ReadM2Collision(modelData);
                if (model.Triangles == 0)
                    continue;

                std::cout << "m2_file=" << id << " collision_vertices=" << model.Vertices
                    << " collision_triangles=" << model.Triangles << '\n';
                foundM2 = true;
                if (!output.empty() && !exported)
                {
                    std::string name = RawModelName(id);
                    if (output.filename().string() != name)
                        throw std::runtime_error("M2 output filename must match the actual FileDataID");

                    std::vector<std::uint8_t> artifact = SerializeRawM2(modelData);
                    WriteVerificationArtifact(output, artifact, ".xxx");
                    std::cout << "m2_raw_artifact=" << output.string() << " bytes=" << artifact.size()
                        << " magic=VMAP048 experimental=true\n";
                    exported = true;
                }

                if (!placementOutput.empty() && !placementExported)
                {
                    std::string name = RawModelName(id);
                    if (placementOutput.filename() != "dir_bin" ||
                        !std::filesystem::is_regular_file(placementOutput.parent_path() / name))
                        throw std::runtime_error("placement needs matching raw model next to dir_bin");

                    auto found = std::find_if(refs.M2Placements.begin(), refs.M2Placements.end(),
                        [id](M2Placement const& placement) { return placement.FileDataId == id; });
                    if (found == refs.M2Placements.end())
                        throw std::runtime_error("no real model placement available");

                    auto bytes = SerializeSingleM2Placement(*found, mapId, tileX, tileY, name);
                    WriteVerificationArtifact(placementOutput, bytes, "");
                    std::cout << "placement_artifact=" << placementOutput.string() << " bytes=" << bytes.size()
                        << " unique_id=" << found->UniqueId << " scale=" << float(found->Scale) / 1024.0f
                        << " map=" << mapId << " tileX=" << tileX << " tileY=" << tileY << '\n';
                    placementExported = true;
                }

                break;
            }
            catch (std::runtime_error const& error)
            {
                std::cout << "m2_sample_unavailable=" << id << " reason=" << error.what() << '\n';
            }
        }

        bool foundWmo = false;
        for (auto id : refs.WmoIds)
        {
            try
            {
                WmoRootReference root = ReadWmoRoot(ReadTerrainFile(storage, id));
                std::cout << "wmo_root=" << id << " groups_declared=" << root.Groups
                    << " group_refs=" << root.GroupIds.size() << '\n';
                std::size_t checkedGroups = 0;
                for (auto groupId : root.GroupIds)
                {
                    if (++checkedGroups > 4)
                        break;

                    try
                    {
                        CollisionGeometry group = ReadWmoGroup(ReadTerrainFile(storage, groupId));
                        std::cout << "wmo_group=" << groupId << " vertices=" << group.Vertices
                            << " triangles=" << group.Triangles << " bsp_refs=" << group.BspReferences << '\n';
                        if (group.BspReferences)
                        {
                            foundWmo = true;
                            break;
                        }
                    }
                    catch (std::runtime_error const& error)
                    {
                        std::cout << "wmo_group_unavailable=" << groupId << " reason=" << error.what() << '\n';
                    }
                }

                break; // One root WMO sample per object ADT.
            }
            catch (std::runtime_error const& error)
            {
                std::cout << "wmo_root_unavailable=" << id << " reason=" << error.what() << '\n';
                break;
            }
        }

        std::cout << "collision_sample_m2=" << foundM2 << " collision_sample_wmo=" << foundWmo
            << " complete_vmap=false\n";
    }

    if (!output.empty() && !exported)
        throw std::runtime_error("no raw M2 model artifact was generated");

    if (!placementOutput.empty() && !placementExported)
        throw std::runtime_error("no real M2 placement artifact was generated");
}

bool ParseUint(std::string_view text, std::uint32_t& value)
{
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

int Fail(char const* message)
{
    std::cerr << message << " (CascLib error " << GetCascError() << ")\n";
    return 1;
}
}

int main(int argc, char** argv)
{
    bool mapInventory = argc >= 4 && std::string_view(argv[3]) == "--map-inventory";
    bool inventoryFile = mapInventory && argc == 6 && std::string_view(argv[4]) == "--inventory-output";
    if (mapInventory && argc != 4 && !inventoryFile)
    {
        std::cerr << "Map inventory accepts only optional --inventory-output PATH.\n";
        return 2;
    }
    bool surfaceSamples = argc == 7 && std::string_view(argv[6]) == "--surface-samples";
    if (argc != 3 && !mapInventory && !surfaceSamples && argc != 6 && argc != 8 &&
        argc != 9 && argc != 10 && argc != 11)
    {
        std::cerr << "Usage: forever_casc_probe <client root> <DB2 FileDataID | --display-asset-headers> "
            "[--map-inventory [--inventory-output path] | mapId tileX tileY [worldX worldY [--map-output path | --liquid-output path]]]\n"
            "       forever_casc_probe <client root> 1349477 mapId tileX tileY --surface-samples < XY rows\n";
        return 2;
    }

    bool assetHeaders = argc == 3 && std::string_view(argv[2]) == "--display-asset-headers";
    std::vector<std::uint32_t> assetIds;
    if (assetHeaders)
    {
        try
        {
            assetIds = ReadDisplayAssetIds(std::cin);
        }
        catch (std::runtime_error const& error)
        {
            std::cerr << error.what() << '\n';
            return 2;
        }
    }

    std::string_view idText(argv[2]);
    std::uint32_t fileDataId = 0;
    if (!assetHeaders && (!ParseUint(idText, fileDataId) || fileDataId == 0))
    {
        std::cerr << "FileDataID must be a positive uint32.\n";
        return 2;
    }

    if (mapInventory && fileDataId != 1349477)
    {
        std::cerr << "Map inventory requires Map.db2 FileDataID 1349477.\n";
        return 2;
    }

    std::uint32_t selectedMap = 0;
    std::uint32_t tileX = 0;
    std::uint32_t tileY = 0;
    if (!mapInventory && argc >= 6 && (fileDataId != 1349477 || !ParseUint(argv[3], selectedMap) ||
        !ParseUint(argv[4], tileX) || !ParseUint(argv[5], tileY) || tileX >= 64 || tileY >= 64))
    {
        std::cerr << "Terrain selection requires Map.db2 and valid mapId/tileX/tileY.\n";
        return 2;
    }

    std::vector<TerrainWorldSamplePoint> surfacePoints;
    if (surfaceSamples)
    {
        try
        {
            surfacePoints = ReadTerrainWorldSamples(std::cin, tileX, tileY);
        }
        catch (std::runtime_error const& error)
        {
            std::cerr << error.what() << '\n';
            return 2;
        }
    }

    std::optional<TerrainSamplePoint> point;
    if (argc >= 8)
    {
        std::string_view xText(argv[6]);
        std::string_view yText(argv[7]);
        float worldX = 0;
        float worldY = 0;
        auto [xEnd, xError] = std::from_chars(xText.data(), xText.data() + xText.size(), worldX);
        auto [yEnd, yError] = std::from_chars(yText.data(), yText.data() + yText.size(), worldY);
        if (xError != std::errc{} || yError != std::errc{} || xEnd != xText.data() + xText.size() ||
            yEnd != yText.data() + yText.size() || !std::isfinite(worldX) || !std::isfinite(worldY))
        {
            std::cerr << "World coordinates must be finite numbers.\n";
            return 2;
        }

        constexpr double GridSize = 533.33333;
        point = TerrainSamplePoint{
            static_cast<float>((32.0 - worldX / GridSize - tileY) * 128),
            static_cast<float>((32.0 - worldY / GridSize - tileX) * 128) };
    }

    bool collisionProbe = argc == 9 && std::string_view(argv[8]) == "--collision-probe";
    bool objectInventory = argc == 9 && std::string_view(argv[8]) == "--object-inventory";
    bool collisionPlan = argc == 9 && std::string_view(argv[8]) == "--collision-plan";
    bool wmoInventory = argc == 9 && std::string_view(argv[8]) == "--wmo-inventory";
    bool doodadInventory = argc == 9 && std::string_view(argv[8]) == "--wmo-doodad-inventory";
    bool complexInventory = argc == 9 && std::string_view(argv[8]) == "--wmo-complex-inventory";
    bool fifthLiquidInventory = argc == 9 && std::string_view(argv[8]) == "--wmo-legacy-liquid-inventory";
    bool sixthBoundsInventory = argc == 9 && std::string_view(argv[8]) == "--wmo-candidate-bounds";
    if (argc == 9 && !collisionProbe && !objectInventory && !collisionPlan && !wmoInventory && !doodadInventory &&
        !complexInventory && !fifthLiquidInventory && !sixthBoundsInventory)
    {
        std::cerr << "Expected a collision, object, WMO or doodad inventory/plan option after coordinates.\n";
        return 2;
    }

    std::filesystem::path output;
    std::filesystem::path liquidOutput;
    std::filesystem::path modernOutput;
    std::filesystem::path modelOutput;
    std::filesystem::path placementOutput;
    std::filesystem::path tileOutput;
    std::filesystem::path wmoOutput;
    std::filesystem::path wmoLiquidOutput;
#ifdef FOREVER_NATIVE_G3D
    std::filesystem::path dryCollisionOutput;
    auto collisionExportMode = CollisionExportMode::Dry;
    std::filesystem::path embeddedOutput;
    std::filesystem::path combinedOutput;
    std::filesystem::path multigroupOutput;
    std::filesystem::path dryRootOutput;
    std::filesystem::path complexOutput;
    std::uint32_t dryRootId = 0;
#endif
    if (argc == 10)
    {
        if (std::string_view(argv[8]) == "--map-output")
            output = argv[9];
        else if (std::string_view(argv[8]) == "--liquid-output")
            liquidOutput = argv[9];
        else if (std::string_view(argv[8]) == "--modern-terrain-output")
            modernOutput = argv[9];
        else if (std::string_view(argv[8]) == "--m2-output")
        {
            collisionProbe = true;
            modelOutput = argv[9];
        }
        else if (std::string_view(argv[8]) == "--placement-output")
        {
            collisionProbe = true;
            placementOutput = argv[9];
        }
        else if (std::string_view(argv[8]) == "--m2-tile-output")
            tileOutput = argv[9];
        else if (std::string_view(argv[8]) == "--wmo-output")
            wmoOutput = argv[9];
        else if (std::string_view(argv[8]) == "--wmo-liquid-output")
            wmoLiquidOutput = argv[9];
#ifdef FOREVER_NATIVE_G3D
        else if (std::string_view(argv[8]) == "--dry-collision-tile-output")
            dryCollisionOutput = argv[9];
        else if (std::string_view(argv[8]) == "--fifth-collision-tile-output")
        {
            dryCollisionOutput = argv[9];
            collisionExportMode = CollisionExportMode::Fifth;
        }
        else if (std::string_view(argv[8]) == "--sixth-collision-tile-output")
        {
            dryCollisionOutput = argv[9];
            collisionExportMode = CollisionExportMode::Sixth;
        }
        else if (std::string_view(argv[8]) == "--wmo-embedded-output")
            embeddedOutput = argv[9];
        else if (std::string_view(argv[8]) == "--wmo-combined-output")
            combinedOutput = argv[9];
        else if (std::string_view(argv[8]) == "--wmo-multigroup-output")
            multigroupOutput = argv[9];
        else if (std::string_view(argv[8]) == "--wmo-complex-output")
            complexOutput = argv[9];
#endif
        else
        {
            std::cerr << "Expected --map-output, --liquid-output, --modern-terrain-output, --m2-output, --placement-output, "
                "--wmo-output or --wmo-liquid-output.\n";
            return 2;
        }
    }

    if (argc == 11)
    {
#ifdef FOREVER_NATIVE_G3D
        if (std::string_view(argv[8]) == "--wmo-dry-root-output" && ParseUint(argv[10], dryRootId) &&
            (dryRootId == 111538 || dryRootId == 7556033))
            dryRootOutput = argv[9];
        else
#endif
        {
            std::cerr << "Expected native --wmo-dry-root-output <directory> <111538|7556033>.\n";
            return 2;
        }
    }

    CASC_OPEN_STORAGE_ARGS args{};
    args.Size = sizeof(args);
    args.szLocalPath = argv[1];
    args.szCodeName = "wowf";
    args.dwLocaleMask = CASC_LOCALE_ZHCN;
    HANDLE rawStorage = nullptr;
    // Local-only storage; never fetch missing files from a CDN.
    if (!CascOpenStorageEx(nullptr, &args, false, &rawStorage))
        return Fail("Unable to open local wowf storage");

    std::unique_ptr<void, decltype(&CascCloseStorage)> storage(rawStorage, &CascCloseStorage);
    CASC_STORAGE_PRODUCT product{};
    if (!CascGetStorageInfo(storage.get(), CascStorageProduct, &product, sizeof(product), nullptr))
        return Fail("Unable to read CASC product metadata");

    if (product.BuildNumber != TargetBuild)
    {
        std::cerr << "Unexpected CASC build: " << product.BuildNumber << " (expected " << TargetBuild << ")\n";
        return 1;
    }

    if (assetHeaders)
    {
        ReportDisplayAssetHeaders(storage.get(), assetIds);
        return 0;
    }

    HANDLE rawFile = nullptr;
    // Do not zero-fill encrypted or missing blocks, which would disguise unreadable data.
    if (!CascOpenFile(storage.get(), CASC_FILE_DATA_ID(fileDataId), CASC_LOCALE_ZHCN,
            CASC_OPEN_BY_FILEID | CASC_STRICT_DATA_CHECK, &rawFile))
        return Fail("Unable to open requested local FileDataID");

    std::unique_ptr<void, decltype(&CascCloseFile)> file(rawFile, &CascCloseFile);
    ULONGLONG size = 0;
    if (!CascGetFileSize64(file.get(), &size))
        return Fail("Unable to read DB2 size");

    constexpr ULONGLONG MaxTableBytes = 128ULL * 1024 * 1024;
    if (!size || size > MaxTableBytes)
    {
        std::cerr << "DB2 file size outside probe limit.\n";
        return 1;
    }

    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    DWORD bytesRead = 0;
    bool partial = false;
    if (!CascReadFile(file.get(), data.data(), static_cast<DWORD>(data.size()), &bytesRead) ||
        bytesRead != data.size())
    {
        DWORD const readError = GetCascError();
        std::optional<std::size_t> prefix = ReportReadableMetadata(file.get(), size);
        std::cerr << "Unable to read complete local DB2 file (CascLib error " << readError << ")\n";
        if (!prefix || *prefix < 204 || *prefix >= size)
            return 1;

        data.resize(*prefix);
        bytesRead = 0;
        if (!CascSetFilePointer64(file.get(), 0, nullptr, FILE_BEGIN) ||
            !CascReadFile(file.get(), data.data(), static_cast<DWORD>(data.size()), &bytesRead) ||
            bytesRead != data.size())
            return Fail("Unable to read strict unencrypted WDC5 prefix");

        partial = true;
    }

    try
    {
        if (fileDataId == 1572924)
        {
            auto catalog = ReadItemSparsePrefix(data, static_cast<std::size_t>(size));
            std::cout << "build=" << product.BuildNumber << " fileDataId=" << fileDataId << " bytes=" << size
                << " format=WDC5\n";
            std::cout << "tableHash=0x" << std::uppercase << std::hex << catalog.TableHash
                << " layoutHash=0x" << catalog.LayoutHash << std::dec << '\n';
            std::cout << "records_declared=" << catalog.DeclaredRecords
                << " readable_records=" << catalog.Records.size() - catalog.ReadableCopies
                << " unavailable_records=" << catalog.UnavailableRecords
                << " encrypted_sections=" << catalog.EncryptedSections << " copies=" << catalog.ReadableCopies
                << " unavailable_copies=" << catalog.UnavailableCopies << '\n';
            std::cout << "sparse_catalog data_start=" << catalog.DataStart << " catalog_offset=" << catalog.CatalogOffset
                << " prefix_bytes=" << data.size() << " external_id_mismatches=" << catalog.ExternalIdMismatches << '\n';
            for (auto const& row : catalog.Records)
                std::cout << "itemSparseID=" << row.Id << " source=" << row.SourceId
                    << " offset=" << row.Offset << " length=" << row.Length << '\n';

            std::cout << DescribeItemSparseFields(data, catalog);
            return 3;
        }

        Wdc5Table table = partial ? ReadWdc5Prefix(data, static_cast<std::size_t>(size)) : ReadWdc5(data);
        std::cout << "build=" << product.BuildNumber << " fileDataId=" << fileDataId << " bytes=" << size
            << " format=WDC5\n";
        std::cout << "tableHash=0x" << std::uppercase << std::hex << table.TableHash
            << " layoutHash=0x" << table.LayoutHash << std::dec << "\n";
        std::cout << "records_declared=" << table.RecordCount << " readable_records=" << table.RecordIds.size()
            << " unavailable_records=" << table.UnavailableRecords << " encrypted_sections=" << table.EncryptedSections
            << " copies=" << table.CopyCount
            << " recordSize=" << table.RecordSize << " fields=" << table.FieldCount
            << " totalFields=" << table.TotalFieldCount << " sections=" << table.Sections.size()
            << " strings=" << table.StringBytes << " minId=" << table.MinId << " maxId=" << table.MaxId << '\n';
        std::array<unsigned, 6> counts{};
        for (Wdc5Column const& column : table.Columns)
            ++counts[column.Compression];

        std::cout << "compression none=" << counts[0] << " immediate=" << counts[1]
            << " common=" << counts[2] << " pallet=" << counts[3] << " palletArray=" << counts[4]
            << " signedImmediate=" << counts[5] << '\n';
        if (mapInventory)
        {
            auto maps = ReadMapInventory(data, table);
            struct WdtResult { std::optional<WdtInventory> Inventory; std::string Error; };
            std::map<std::uint32_t, WdtResult> wdts;
            std::ostringstream manifest;
            if (inventoryFile)
                manifest << "# target_build=" << TargetBuild << " map_layout=D43AFAC3 declared=" << table.RecordCount
                    << " unavailable=" << table.UnavailableRecords << '\n'
                    << "kind\tmap_id\twdt_id\tx\ty\troot_adt\tobj0_adt\tobj1_adt\ttex0_adt\tstatus\n";
            auto mapLine = [&](std::uint32_t mapId, std::uint32_t wdtId, std::string_view status)
            {
                if (inventoryFile)
                    manifest << "map\t" << mapId << '\t' << wdtId << "\t\t\t\t\t\t\t" << status << '\n';
            };
            std::size_t fieldFailures = 0, noWdt = 0, wdtFailures = 0, readableWdtMaps = 0,
                emptyWdtMaps = 0, presentTiles = 0, rootTiles = 0;
            for (auto const& entry : maps)
            {
                std::cout << "inventory mapId=" << entry.MapId;
                if (!entry.Reference)
                {
                    ++fieldFailures;
                    mapLine(entry.MapId, 0, "unreadable_fields");
                    std::cout << " status=unreadable_fields reason=" << entry.Failure << '\n';
                    continue;
                }
                if (entry.Reference->WdtFileDataId <= 0)
                {
                    ++noWdt;
                    mapLine(entry.MapId, 0, "no_wdt_reference");
                    std::cout << " status=no_wdt_reference\n";
                    continue;
                }
                auto id = static_cast<std::uint32_t>(entry.Reference->WdtFileDataId);
                auto [it, inserted] = wdts.try_emplace(id);
                if (inserted)
                {
                    try { it->second.Inventory = ReadWdtInventory(ReadTerrainFile(storage.get(), id)); }
                    catch (std::runtime_error const& error) { it->second.Error = error.what(); }
                }
                auto const& result = it->second;
                std::cout << " wdtFileDataId=" << id;
                if (!result.Inventory)
                {
                    ++wdtFailures;
                    mapLine(entry.MapId, id, "unreadable_or_unsupported_wdt");
                    std::cout << " status=unreadable_or_unsupported_wdt reason=" << result.Error << '\n';
                    continue;
                }
                auto const& wdt = *result.Inventory;
                ++readableWdtMaps;
                if (wdt.PresentTiles.empty()) ++emptyWdtMaps;
                presentTiles += wdt.PresentTiles.size();
                rootTiles += wdt.TilesWithRootId;
                mapLine(entry.MapId, id, wdt.PresentTiles.empty()
                    ? (wdt.HasGlobalWmoChunk ? "wdt_global_wmo_metadata" : "wdt_empty") : "wdt_metadata");
                if (inventoryFile)
                    for (auto const& tile : wdt.PresentTiles)
                        manifest << "tile\t" << entry.MapId << '\t' << id << '\t' << tile.X << '\t' << tile.Y
                            << '\t' << tile.RootAdt << '\t' << tile.Obj0Adt << '\t' << tile.Obj1Adt << '\t'
                            << tile.Tex0Adt << '\t' << (tile.RootAdt ? "root_reference" : "missing_root_reference") << '\n';
                std::cout << " status=metadata_only presentTiles=" << wdt.PresentTiles.size()
                    << " rootIds=" << wdt.TilesWithRootId << " maid=" << wdt.HasFileDataIds
                    << " globalWmoChunk=" << wdt.HasGlobalWmoChunk << '\n';
            }
            std::cout << "inventory_summary rows=" << maps.size() << " encrypted_unavailable=" << table.UnavailableRecords
                << " field_failures=" << fieldFailures << " no_wdt_reference=" << noWdt << " wdt_failures=" << wdtFailures
                << " readable_wdt_maps=" << readableWdtMaps << " empty_wdt_maps=" << emptyWdtMaps
                << " unique_wdt_attempts=" << wdts.size() << " present_tile_refs=" << presentTiles
                << " root_id_tile_refs=" << rootTiles << " raw_asset_exports=0\n";
            if (inventoryFile)
            {
                manifest << "# complete=1 map_rows=" << maps.size() << " tile_rows=" << presentTiles
                    << " root_rows=" << rootTiles << " encrypted_unavailable=" << table.UnavailableRecords << '\n';
                std::string content = manifest.str();
                auto bytes = std::span(reinterpret_cast<std::uint8_t const*>(content.data()), content.size());
                WriteVerificationArtifact(argv[5], bytes, ".tsv");
                std::cout << "inventory_manifest=" << argv[5] << " bytes=" << content.size() << '\n';
            }
            return partial ? 3 : (fieldFailures || wdtFailures ? 4 : 0);
        }
        else if (argc >= 6)
        {
            Wdc5MapReference entry = ReadMapReference(data, table, selectedMap);
            if (entry.WdtFileDataId <= 0)
                throw std::runtime_error("selected map has no valid WDT FileDataID");

            std::vector<std::uint8_t> wdt = ReadTerrainFile(storage.get(),
                static_cast<std::uint32_t>(entry.WdtFileDataId));
            WdtTile tile = ReadWdtTile(wdt, tileX, tileY);
            bool const dryModern = selectedMap == 0 && tileX == 28 && tileY == 28 &&
                entry.WdtFileDataId == 775971 && tile.RootAdt == 777127 &&
                tile.Obj0Adt == 777128 && tile.Obj1Adt == 777129;
            if (!modernOutput.empty())
            {
                bool const first = selectedMap == 1 && tileX == 30 && tileY == 12 &&
                    entry.WdtFileDataId == 782779 && tile.RootAdt == 784305;
                bool const second = selectedMap == 1 && tileX == 39 && tileY == 33 &&
                    entry.WdtFileDataId == 782779 && tile.RootAdt == 786440;
                auto base = std::filesystem::canonical("build-forever-casc/verification");
                auto name = dryModern ? "modern-0-28-28.mterrain" :
                    first ? "modern-1-30-12.mterrain" : "modern-1-39-33.mterrain";
                if ((!first && !second && !dryModern) ||
                    std::filesystem::absolute(modernOutput).lexically_normal() != base / name ||
                    std::filesystem::exists(std::filesystem::symlink_status(modernOutput)))
                    throw std::runtime_error("modern terrain output requires an exact new verification file");
            }
            std::cout << "mapId=" << entry.MapId << " directory=" << entry.Directory << " wdtFileDataId="
                << entry.WdtFileDataId << " wdtVersion=" << tile.Version << " presentTiles=" << tile.PresentTiles
                << " tilesWithRootId=" << tile.TilesWithRootId << " tileX=" << tileX << " tileY=" << tileY
                << " rootAdt=" << tile.RootAdt << " obj0Adt=" << tile.Obj0Adt << " obj1Adt=" << tile.Obj1Adt
                << " tex0Adt=" << tile.Tex0Adt << '\n';
            std::vector<std::uint8_t> adt = ReadTerrainFile(storage.get(), tile.RootAdt);
            if (surfaceSamples)
            {
                std::cout << std::setprecision(9) << "surface_samples=true build=" << TargetBuild
                    << " map=" << selectedMap << " tile_x=" << tileX << " tile_y=" << tileY
                    << " wdt=" << entry.WdtFileDataId << " root=" << tile.RootAdt
                    << " count=" << surfacePoints.size() << '\n';
                // Decode from the same verified in-memory ADT for every point.
                for (auto const& xy : surfacePoints)
                {
                    auto sample = ReadAdtTerrain(adt, xy.Local).Sample;
                    if (!sample)
                        throw std::runtime_error("source surface sample absent");

                    std::cout << "surface_xy=" << xy.X << ',' << xy.Y << " height=" << sample->Height
                        << " area=" << sample->AreaId << " hole=" << sample->Hole << '\n';
                }
                return partial ? 3 : 0;
            }

            AdtTerrain terrain = ReadAdtTerrain(adt, point);
            std::cout << "terrain_validated=true adtVersion=" << terrain.Version << " adtBytes=" << adt.size()
                << " MCNK=" << terrain.Cells << " heightSamples=" << terrain.HeightSamples
                << " minHeight=" << terrain.MinHeight << " maxHeight=" << terrain.MaxHeight << '\n';
            if (terrain.Sample)
                std::cout << "sample_height=" << terrain.Sample->Height << " areaId=" << terrain.Sample->AreaId
                    << " terrain_hole=" << terrain.Sample->Hole << '\n';
            std::cout << "lowResHoleCells=" << terrain.LowResHoleCells
                << " highResHoleCells=" << terrain.HighResHoleCells
                << " highResUnrepresentableCells=" << terrain.HighResUnrepresentableCells
                << " legacyLiquidCells=" << terrain.LegacyLiquidCells
                << " liquidCells=" << terrain.LiquidCells << " liquidLayers=" << terrain.LiquidLayers;
            if (terrain.LiquidLayers)
                std::cout << " minLiquidLevel=" << terrain.MinLiquidLevel
                    << " maxLiquidLevel=" << terrain.MaxLiquidLevel;
            std::cout << " liquidTypes=";
            for (auto type : terrain.LiquidTypes)
                std::cout << type << ' ';
            std::cout << " liquidFormats=";
            for (auto format : terrain.LiquidFormats)
                std::cout << format << ' ';
            std::cout << '\n';
            std::cout << "maxLiquidLayersPerCell=" << terrain.MaxLiquidLayersPerCell
                << " multiLiquidCells=" << terrain.MultiLiquidCells << " multiWetLayerCells=" << terrain.MultiWetLayerCells
                << " overlappingLiquidSquares=" << terrain.OverlappingLiquidSquares
                << " multipleWetTypesCells=" << terrain.MultipleWetTypesCells << '\n';
            if (!modernOutput.empty() && dryModern && (adt.size() != 454788 || terrain.Cells != 256 ||
                terrain.HeightSamples != 37120 || terrain.HighResHoleCells != 3 || terrain.LowResHoleCells ||
                terrain.HighResUnrepresentableCells || terrain.LegacyLiquidCells || terrain.LiquidCells ||
                terrain.LiquidLayers || !terrain.LiquidPairs.empty()))
                throw std::runtime_error("sixth dry modern terrain source evidence differs");

            auto writeModern = [&](ModernTerrainGrid const& modern, std::optional<TerrainSample> const& source)
            {
                auto tx = static_cast<std::uint16_t>(tileX), ty = static_cast<std::uint16_t>(tileY);
                auto id = static_cast<std::uint32_t>(entry.WdtFileDataId);
                auto bytes = SerializeModernTerrain(modern, TargetBuild, selectedMap, tx, ty, id, tile.RootAdt);
                auto back = std::make_unique<ModernTerrainGrid>(
                    ReadModernTerrain(bytes, TargetBuild, selectedMap, tx, ty, id, tile.RootAdt));
                if (SerializeModernTerrain(*back, TargetBuild, selectedMap, tx, ty, id, tile.RootAdt) != bytes)
                    throw std::runtime_error("modern terrain roundtrip differs");
                if (point && source)
                {
                    TerrainSample sample = SampleModernTerrain(*back, *point);
                    if (sample.Height != source->Height || sample.AreaId != source->AreaId || sample.Hole != source->Hole)
                        throw std::runtime_error("modern terrain source sample differs");
                }
                if (std::filesystem::space(modernOutput.parent_path()).available < (1ULL << 30) + bytes.size())
                    throw std::runtime_error("modern terrain output would violate disk reserve");
                WriteVerificationArtifact(modernOutput, bytes, ".mterrain");
                std::cout << "modern_terrain_artifact=" << modernOutput.string() << " bytes=" << bytes.size()
                    << " cells=256 heights=37120 layers=" << back->Layers.size() << " experimental=true\n";
            };
            if (!terrain.LiquidPairs.empty())
            {
                std::vector<std::uint8_t> typesData = ReadTerrainFile(storage.get(), 1371380);
                std::vector<std::uint8_t> materialsData = ReadTerrainFile(storage.get(), 1132538);
                Wdc5Table types = ReadWdc5(typesData);
                Wdc5Table materials = ReadWdc5(materialsData);
                std::vector<LiquidFormatResolution> resolutions;
                for (auto const& [typeId, rawFormat] : terrain.LiquidPairs)
                {
                    Wdc5LiquidType liquid = ReadLiquidType(typesData, types, typeId);
                    std::uint32_t materialFormat =
                        ReadLiquidMaterialFormat(materialsData, materials, liquid.MaterialId);
                    std::uint32_t effectiveFormat = rawFormat < 42 ? rawFormat : (typeId == 2 ? 2 : materialFormat);
                    if (effectiveFormat > 5)
                        throw std::runtime_error("unsupported liquid vertex format");

                    resolutions.push_back({typeId, rawFormat, effectiveFormat, liquid.SoundBank});
                    std::cout << "liquid_type=" << typeId << " raw_format=" << rawFormat
                        << " material_id=" << liquid.MaterialId << " sound_bank=" << liquid.SoundBank
                        << " effective_vertex_format=" << effectiveFormat << '\n';
                }
                auto grid = output.empty() ? nullptr : std::make_unique<TerrainGrid>();
                auto modern = modernOutput.empty() ? nullptr : std::make_unique<ModernTerrainGrid>();
                std::vector<LiquidLayer> layers;
                AdtTerrain liquid = ReadAdtTerrain(adt, point, resolutions, grid.get(),
                    liquidOutput.empty() ? nullptr : &layers, modern.get());
                std::cout << "liquid_vertices_validated=true layers=" << liquid.LiquidVertexLayers
                    << " heightSamples=" << liquid.LiquidHeightSamples << " depthBytes=" << liquid.LiquidDepthBytes
                    << " wetSquares=" << liquid.WetSquares << " minVertexHeight=" << liquid.MinLiquidVertex
                    << " maxVertexHeight=" << liquid.MaxLiquidVertex << '\n';
                if (!liquidOutput.empty())
                {
                    auto bytes = SerializeLiquidLayers(layers, TargetBuild, selectedMap,
                        static_cast<std::uint16_t>(tileX), static_cast<std::uint16_t>(tileY),
                        static_cast<std::uint32_t>(entry.WdtFileDataId), tile.RootAdt);
                    WriteVerificationArtifact(liquidOutput, bytes, ".mliq2");
                    std::cout << "liquid_artifact=" << liquidOutput.string() << " bytes=" << bytes.size()
                        << " format_version=1 experimental=true\n";
                }
                if (modern)
                    writeModern(*modern, liquid.Sample);
                if (grid)
                {
                    auto bytes = SerializeLegacyMap(*grid, TargetBuild);
                    WriteVerificationArtifact(output, bytes, ".map");
                    std::cout << "map_artifact=" << output.string() << " bytes=" << bytes.size()
                        << " format_version=9 experimental=true\n";
                }
            }
            else if (!modernOutput.empty() && dryModern)
            {
                auto modern = std::make_unique<ModernTerrainGrid>();
                auto dry = ReadAdtTerrain(adt, point, {}, nullptr, nullptr, modern.get());
                if (!modern->Layers.empty() || dry.LiquidLayers || dry.LegacyLiquidCells)
                    throw std::runtime_error("sixth dry modern terrain contains unexpected liquid");
                writeModern(*modern, dry.Sample);
            }
            else if (!liquidOutput.empty() || !modernOutput.empty())
                throw std::runtime_error("no verified MH2O layers for liquid or modern terrain artifact");
            else if (!output.empty())
            {
                auto grid = std::make_unique<TerrainGrid>();
                ReadAdtTerrain(adt, point, {}, grid.get());
                auto bytes = SerializeLegacyMap(*grid, TargetBuild);
                WriteVerificationArtifact(output, bytes, ".map");
                std::cout << "map_artifact=" << output.string() << " bytes=" << bytes.size()
                    << " format_version=9 experimental=true\n";
            }

            if (collisionProbe)
                ProbeCollision(storage.get(), tile, modelOutput, placementOutput, selectedMap, tileX, tileY);
            if (!tileOutput.empty())
                ExportM2Tile(storage.get(), tile, tileOutput, selectedMap, tileX, tileY);
            if (objectInventory)
                InventoryObjectTile(storage.get(), tile);
            if (collisionPlan)
                PlanTileCollision(storage.get(), tile);
            if (wmoInventory)
                InventoryWmoTile(storage.get(), tile);
            if (doodadInventory)
                InventoryWmoDoodads(storage.get(), tile);
            if (complexInventory)
                InventoryComplexWmo(storage.get(), tile);
            if (fifthLiquidInventory)
            {
                if (selectedMap != 1 || tileX != 30 || tileY != 12 || entry.WdtFileDataId != 782779 ||
                    tile.RootAdt != 784305 || tile.Obj0Adt != 784306 || tile.Obj1Adt != 784307)
                    throw std::runtime_error("legacy WMO liquid inventory requires exact fifth tile source identity");
                InventoryFifthWmoLiquid(storage.get(), tile);
            }
            if (sixthBoundsInventory)
            {
                if (selectedMap || tileX != 28 || tileY != 28 || entry.WdtFileDataId != 775971 ||
                    tile.RootAdt != 777127 || tile.Obj0Adt != 777128 || tile.Obj1Adt != 777129)
                    throw std::runtime_error("WMO bounds inventory requires exact sixth tile source identity");
                InventorySixthWmoBounds(storage.get(), tile);
            }
            if (!wmoOutput.empty())
                ExportSingleWmo(storage.get(), tile, wmoOutput, selectedMap, tileX, tileY);
            if (!wmoLiquidOutput.empty())
                ExportSingleWmo(storage.get(), tile, wmoLiquidOutput, selectedMap, tileX, tileY, true);
#ifdef FOREVER_NATIVE_G3D
            if (!dryCollisionOutput.empty())
                ExportDryCollisionTile(storage.get(), tile, selectedMap, tileX, tileY,
                    static_cast<std::uint32_t>(entry.WdtFileDataId), dryCollisionOutput, collisionExportMode);
            if (!embeddedOutput.empty())
                ExportEmbeddedM2Sample(storage.get(), tile, embeddedOutput, selectedMap, tileX, tileY);
            if (!combinedOutput.empty())
                ExportEmbeddedM2Sample(storage.get(), tile, combinedOutput, selectedMap, tileX, tileY, true);
            if (!multigroupOutput.empty())
                ExportEmbeddedM2Sample(storage.get(), tile, multigroupOutput, selectedMap, tileX, tileY, true, 110750);
            if (!dryRootOutput.empty())
                ExportEmbeddedM2Sample(storage.get(), tile, dryRootOutput, selectedMap, tileX, tileY, true, dryRootId);
            if (!complexOutput.empty())
                ExportEmbeddedM2Sample(storage.get(), tile, complexOutput, selectedMap, tileX, tileY, true, 7962574);
#endif

        }
        else if (fileDataId == 1349477)
        {
            for (std::uint32_t mapId : {0U, 1U})
            {
                Wdc5MapReference entry = ReadMapReference(data, table, mapId);
                std::cout << "mapId=" << entry.MapId << " directory=" << entry.Directory
                    << " wdtFileDataId=" << entry.WdtFileDataId << '\n';
            }
        }
        else
        {
            std::string summary = DescribeCatalog(data, table, fileDataId);
            if (!summary.empty())
                std::cout << summary << '\n';
        }
    }
    catch (std::runtime_error const& error)
    {
        std::cerr << "Client data validation failed: " << error.what() << '\n';
        if (std::string_view(error.what()) == "WDC5 ID mode does not match a verified record layout" &&
            data.size() >= 204 && Read32(data, 0) == 0x35434457 && Read32(data, 4) == 5)
        {
            std::uint32_t fields = Read32(data, 140), index = Read32(data, 172) >> 16;
            std::uint64_t column = 204 + std::uint64_t(Read32(data, 200)) * 40 +
                std::uint64_t(fields) * 4 + std::uint64_t(index) * 24;
            std::cout << "unverified_header=true tableHash=0x" << std::hex << std::uppercase << Read32(data, 152)
                << " layoutHash=0x" << Read32(data, 156) << std::dec << " records=" << Read32(data, 136)
                << " fields=" << fields << " index=" << index << " recordSize=" << Read32(data, 144) << '\n';
            if (index < fields && column <= data.size() && data.size() - column >= 24)
                std::cout << "unverified_index_column=true offset=" << (Read32(data, column) & 0xFFFF)
                    << " size=" << (Read32(data, column) >> 16) << " compression=" << Read32(data, column + 8)
                    << " packedWidth=" << Read32(data, column + 16) << '\n';
        }
        return 1;
    }

    return partial ? 3 : 0;
}
