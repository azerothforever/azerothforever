/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <array>
#include <cstdint>
#include <iosfwd>
#include <limits>
#include <optional>
#include <set>
#include <utility>
#include <vector>
#include <span>
#include <string_view>

// Bounded local display asset inspection only; no complete model or render validation.
std::vector<std::uint32_t> ReadDisplayAssetIds(std::istream& input);
std::string_view ClassifyDisplayAssetHeader(std::span<std::uint8_t const> prefix, std::uint64_t logicalSize);

struct WdtTile
{
    std::uint32_t Version;
    std::uint32_t Flags;
    std::uint32_t PresentTiles;
    std::uint32_t TilesWithRootId;
    std::uint32_t RootAdt;
    std::uint32_t Obj0Adt;
    std::uint32_t Obj1Adt;
    std::uint32_t Tex0Adt;
};

struct WdtTileReference
{
    std::uint32_t X;
    std::uint32_t Y;
    std::uint32_t RootAdt;
    std::uint32_t Obj0Adt;
    std::uint32_t Obj1Adt;
    std::uint32_t Tex0Adt;
};

struct WdtInventory
{
    std::uint32_t Version = 0;
    std::uint32_t Flags = 0;
    bool HasFileDataIds = false;
    bool HasGlobalWmoChunk = false;
    std::uint32_t TilesWithRootId = 0;
    std::vector<WdtTileReference> PresentTiles;
};

// Metadata only. A present tile without FileDataIDs is not extractable by this adapter.
WdtInventory ReadWdtInventory(std::span<std::uint8_t const> data);

struct TerrainSamplePoint
{
    float Row;
    float Column;
};

struct TerrainWorldSamplePoint
{
    float X, Y;
    TerrainSamplePoint Local;
};

std::vector<TerrainWorldSamplePoint> ReadTerrainWorldSamples(std::istream& input,
    std::uint32_t tileX, std::uint32_t tileY);

// Offline static geometry observation, not a gameplay visibility or admission decision.
std::vector<std::array<float, 3>> ReadLocalStaticSamples(std::istream& input,
    std::uint32_t tileX, std::uint32_t tileY, std::array<float, 3> const& start);

struct TerrainSample
{
    float Height;
    std::uint32_t AreaId;
    bool Hole;
};

struct LiquidFormatResolution
{
    std::uint16_t Type;
    std::uint16_t Raw;
    std::uint32_t Effective;
    std::uint32_t SoundBank = 0;
};

struct LiquidLayer
{
    std::uint16_t Cell, Index, Type, Raw;
    std::uint32_t Effective, SoundBank;
    std::uint8_t X, Y, Width, Height;
    float Minimum, Maximum;
    std::uint64_t Coverage;
    bool HasAttributes;
    std::uint64_t Fishable, Deep;
    std::vector<float> Heights;
    std::vector<std::uint8_t> Depth;
};

struct TerrainGrid
{
    std::array<std::uint16_t, 256> Area{};
    std::array<std::uint16_t, 256> Holes{};
    std::array<float, 129 * 129> V9{};
    std::array<float, 128 * 128> V8{};
    std::array<std::uint16_t, 256> LiquidEntries{};
    std::array<std::uint8_t, 256> LiquidFlags{};
    std::array<float, 129 * 129> LiquidHeights{};
    std::vector<std::uint8_t> FlightBounds;
    bool HasLiquid = false;
    bool HasHoles = false;
};

struct ModernTerrainCell
{
    std::uint32_t Area{};
    bool HighResolutionHoles{};
    std::uint64_t HoleBits{};
    std::array<float, 145> Heights{};
};

struct ModernTerrainGrid
{
    std::array<ModernTerrainCell, 256> Cells{};
    std::vector<std::uint8_t> FlightBounds;
    std::vector<LiquidLayer> Layers;
};

struct ModernMesh
{
    std::vector<std::array<float, 3>> Vertices;
    std::vector<std::array<std::uint32_t, 3>> Triangles;
};

struct ModernLiquidMesh
{
    std::uint32_t SourceIndex{};
    ModernMesh Mesh;
};

struct ModernTerrainMesh
{
    ModernMesh Ground;
    std::vector<ModernLiquidMesh> Liquids;
    std::uint32_t HoleSquares{};
};

ModernTerrainMesh BuildModernTerrainMesh(ModernTerrainGrid const& grid, std::uint16_t tileX, std::uint16_t tileY);

struct AdtTerrain
{
    std::uint32_t Version;
    std::uint32_t Cells;
    std::uint32_t HeightSamples;
    float MinHeight;
    float MaxHeight;
    std::optional<TerrainSample> Sample;
    std::uint32_t LowResHoleCells = 0;
    std::uint32_t HighResHoleCells = 0;
    std::uint32_t HighResUnrepresentableCells = 0;
    std::uint32_t LegacyLiquidCells = 0;
    std::uint32_t LiquidCells = 0;
    std::uint32_t LiquidLayers = 0;
    std::uint32_t MaxLiquidLayersPerCell = 0;
    std::uint32_t MultiLiquidCells = 0;
    std::uint32_t MultiWetLayerCells = 0;
    std::uint32_t OverlappingLiquidSquares = 0;
    std::uint32_t MultipleWetTypesCells = 0;
    float MinLiquidLevel = 0;
    float MaxLiquidLevel = 0;
    std::uint32_t LiquidVertexLayers = 0;
    std::uint32_t LiquidHeightSamples = 0;
    std::uint32_t LiquidDepthBytes = 0;
    std::uint32_t WetSquares = 0;
    float MinLiquidVertex = 0;
    float MaxLiquidVertex = 0;
    std::vector<std::uint16_t> LiquidTypes;
    std::vector<std::uint16_t> LiquidFormats;
    std::vector<std::pair<std::uint16_t, std::uint16_t>> LiquidPairs;
};

WdtTile ReadWdtTile(std::span<std::uint8_t const> data, std::uint32_t x, std::uint32_t y);
AdtTerrain ReadAdtTerrain(std::span<std::uint8_t const> data,
    std::optional<TerrainSamplePoint> point = std::nullopt,
    std::span<LiquidFormatResolution const> resolutions = {}, TerrainGrid* grid = nullptr,
    std::vector<LiquidLayer>* layers = nullptr, ModernTerrainGrid* modern = nullptr);

std::vector<std::uint8_t> SerializeModernTerrain(ModernTerrainGrid const& grid,
    std::uint32_t build, std::uint32_t map, std::uint16_t tileX, std::uint16_t tileY,
    std::uint32_t wdt, std::uint32_t root);

ModernTerrainGrid ReadModernTerrain(std::span<std::uint8_t const> data,
    std::uint32_t build, std::uint32_t map, std::uint16_t tileX, std::uint16_t tileY,
    std::uint32_t wdt, std::uint32_t root);

TerrainSample SampleModernTerrain(ModernTerrainGrid const& grid, TerrainSamplePoint point);

std::vector<std::uint8_t> SerializeLiquidLayers(std::span<LiquidLayer const> layers,
    std::uint32_t build, std::uint32_t map, std::uint16_t tileX, std::uint16_t tileY,
    std::uint32_t wdt, std::uint32_t root);

std::vector<LiquidLayer> ReadLiquidLayers(std::span<std::uint8_t const> data,
    std::uint32_t build, std::uint32_t map, std::uint16_t tileX, std::uint16_t tileY,
    std::uint32_t wdt, std::uint32_t root);

struct LiquidSquareSample
{
    std::uint16_t Index, Type, Raw;
    std::uint32_t SoundBank;
    bool HasAttributes, Fishable, Deep;
    std::array<float, 4> Heights;
    std::array<std::uint8_t, 4> Depth;
    double CandidateHeight;
};

std::vector<LiquidSquareSample> QueryLiquidLayers(std::span<LiquidLayer const> layers,
    std::uint16_t cell, double column, double row);

std::vector<std::uint8_t> SerializeLegacyMap(TerrainGrid const& grid, std::uint32_t build);

struct M2Placement
{
    std::uint32_t FileDataId;
    std::uint32_t UniqueId;
    std::array<float, 3> Position;
    std::array<float, 3> Rotation;
    std::uint16_t Scale;

    bool operator==(M2Placement const&) const = default;
};

struct WmoPlacement
{
    std::uint32_t FileDataId;
    std::uint32_t UniqueId;
    std::array<float, 3> Position;
    std::array<float, 3> Rotation;
    std::array<float, 3> Lower;
    std::array<float, 3> Upper;
    std::uint16_t Flags;
    std::uint16_t DoodadSet;
    std::uint16_t NameSet;
    std::uint16_t Scale;

    bool operator==(WmoPlacement const&) const = default;
};

struct ObjectReferences
{
    std::uint32_t DoodadCount = 0;
    std::uint32_t WmoCount = 0;
    std::uint32_t LegacyNameCount = 0;
    std::vector<std::uint32_t> M2Ids;
    std::vector<M2Placement> M2Placements;
    std::vector<std::uint32_t> WmoIds;
    std::vector<WmoPlacement> WmoPlacements;
};

inline constexpr std::size_t MaxTilePlacements = 16384;
inline constexpr std::size_t MaxTileModels = 4096;

struct ObjectTileInventory
{
    std::size_t M2Source = 0;
    std::size_t WmoSource = 0;
    std::vector<M2Placement> M2;
    std::vector<WmoPlacement> Wmo;
};

ObjectTileInventory BuildObjectTileInventory(std::span<ObjectReferences const> sources);

std::uint32_t AllocateLocalCollisionId(std::set<std::uint32_t>& occupied, std::uint64_t& next);
std::size_t AccountCollisionOutput(std::size_t current, std::size_t additional);

struct CollisionPlanBudget
{
    static constexpr std::size_t MaxBytes = 512ULL * 1024 * 1024;
    static constexpr std::size_t MaxFile = 128ULL * 1024 * 1024;
    static constexpr std::size_t MaxPlacements = 2048;
    static constexpr std::size_t MaxParents = 32;
    static constexpr std::size_t MaxGroups = 128;
    static constexpr std::size_t MaxDefinitions = 2048;
    static constexpr std::size_t MaxSelected = 2048;
    static constexpr std::size_t MaxModels = 512;

    std::size_t ReadLimit() const;
    void AccountRead(std::size_t bytes);
    void AccountRoot(std::size_t groups, std::size_t definitions);
    void AccountSelected(std::size_t instances);
    void AccountModel();
    void CheckObjects(ObjectTileInventory const& inventory) const;
    std::size_t Bytes = 0, Groups = 0, Definitions = 0, Selected = 0, Models = 0;
};

struct CollisionGeometry
{
    std::uint32_t Vertices;
    std::uint32_t Triangles;
    std::uint32_t BspReferences;
};

struct WmoRootReference
{
    std::uint32_t Groups;
    std::vector<std::uint32_t> GroupIds;
    std::vector<std::uint8_t> GroupNames;
    std::uint32_t RootId = 0;
    std::uint32_t Flags = 0;
    std::uint32_t DoodadDefinitions = 0;
    std::uint32_t DoodadSets = 0;
    std::uint32_t LodGroupSlots = 0;
    std::uint16_t NumLod = 0;
    bool HasDoodadSets = false;
    bool HasDoodadDefinitions = false;
    bool HasDoodadFileIds = false;
};

struct WmoEmbeddedDefinition
{
    std::uint32_t FileDataId;
    std::uint8_t Flags;
    std::array<float, 3> Position;
    std::array<float, 4> Rotation;
    float Scale;
    std::uint32_t Color;
};

struct WmoEmbeddedData
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> Sets;
    std::vector<WmoEmbeddedDefinition> Definitions;
};

struct WmoGroupInventory
{
    std::uint32_t Flags = 0;
    std::uint32_t Flags2 = 0;
    std::uint32_t NameOffset = 0;
    std::uint16_t ParentGroup = 0xFFFF;
    std::uint16_t NextSplitGroup = 0xFFFF;
    std::uint32_t GroupId = 0;
    std::array<float, 3> Lower{};
    std::array<float, 3> Upper{};
    std::uint32_t LiquidType = 0;
    std::uint32_t LiquidTilesX = 0;
    std::uint32_t LiquidTilesY = 0;
    std::uint32_t LiquidHeights = 0;
    std::uint32_t WetTiles = 0;
    std::array<std::uint32_t, 16> LiquidTileCodes{};
    std::uint8_t LiquidTileHighFlags = 0;
    std::uint64_t LiquidGridFingerprint = 0;
    std::uint32_t CollisionTriangles = 0;
    std::uint32_t BspTriangles = 0;
    std::uint32_t BspNodes = 0;
    std::uint32_t DoodadReferences = 0;
    std::vector<std::uint16_t> DoodadIndices;
    bool HasLiquid = false;
    bool HasWideIndices = false;
    bool HasWideMaterials = false;
};

ObjectReferences ReadObjectReferences(std::span<std::uint8_t const> data,
    std::size_t maxPlacements = std::numeric_limits<std::size_t>::max());
CollisionGeometry ReadM2Collision(std::span<std::uint8_t const> data);
WmoRootReference ReadWmoRoot(std::span<std::uint8_t const> data);
CollisionGeometry ReadWmoGroup(std::span<std::uint8_t const> data, WmoGroupInventory* inventory = nullptr);
bool ShouldSkipWmoGroup(WmoRootReference const& root, WmoGroupInventory const& group);

std::vector<std::uint8_t> SerializeRawM2(std::span<std::uint8_t const> data);

std::vector<M2Placement> DeduplicateM2Placements(std::span<M2Placement const> placements);

std::vector<std::uint8_t> SerializeSingleM2Placement(M2Placement const& placement,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, std::string_view modelName);

std::uint32_t ResolveWmoLiquidType(WmoRootReference const& root, WmoGroupInventory const& group);
// Candidate for the legacy type-15 sentinel; not a general raw export permission.
std::optional<std::uint32_t> InferLegacyWmoLiquidType(WmoRootReference const& root, WmoGroupInventory const& group);
// Exact source evidence only: returns zero for a verified dry group, 13 for a verified wet group.
std::uint32_t VerifyFifthWmoLiquidGroup(WmoRootReference const& root, std::uint32_t sourceId,
    WmoGroupInventory const& group);
struct WmoRawGroupInput
{
    std::span<std::uint8_t const> Data;
    std::uint32_t LiquidType;
};

std::vector<std::uint8_t> SerializeRawWmo(WmoRootReference const& root, std::span<WmoRawGroupInput const> groups,
    bool embeddedVerified = false, bool complexVerified = false, bool fifthLegacyVerified = false);
std::vector<std::uint8_t> SerializeRawSingleWmo(WmoRootReference const& root,
    std::span<std::uint8_t const> group, std::uint32_t liquidType = 0, bool embeddedVerified = false);
std::vector<std::uint8_t> SerializeSingleWmoPlacement(WmoPlacement const& placement,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, std::string_view modelName);

WmoEmbeddedData ReadWmoEmbeddedData(std::span<std::uint8_t const> data, bool preflightAllowShortfall = false);
std::vector<std::uint16_t> SelectWmoDoodads(WmoEmbeddedData const& data, std::uint16_t set,
    std::span<std::uint16_t const> references);

#ifdef FOREVER_NATIVE_G3D
struct EmbeddedM2Transform
{
    std::array<float, 3> Position;
    std::array<float, 3> Rotation;
    float Scale;
};

EmbeddedM2Transform ComputeEmbeddedM2Transform(WmoPlacement const& parent, WmoEmbeddedDefinition const& child);
std::vector<std::uint8_t> SerializeEmbeddedM2Placement(EmbeddedM2Transform const& transform, std::uint32_t uniqueId,
    std::uint32_t mapId, std::uint32_t tileX, std::uint32_t tileY, std::string_view modelName);
#endif
