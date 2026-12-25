/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * AzerothForever bounded WDC5 reader.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct Wdc5Column
{
    std::uint16_t BitOffset;
    std::uint16_t BitSize;
    std::uint32_t ExtraBytes;
    std::uint32_t Compression;
    std::array<std::uint32_t, 3> Parameters;
    std::size_t ExtraOffset = 0;
};

struct Wdc5Section
{
    std::uint32_t Offset;
    std::uint32_t RecordCount;
    std::uint32_t StringBytes;
    std::uint32_t IdBytes;
    std::uint32_t RelationBytes;
    std::uint32_t CopyCount;
    bool Encrypted;
};

struct Wdc5Table
{
    std::uint32_t TableHash;
    std::uint32_t LayoutHash;
    std::uint32_t RecordCount;
    std::uint32_t RecordSize;
    std::uint32_t FieldCount;
    std::uint32_t TotalFieldCount;
    std::uint32_t PackedOffset;
    std::uint32_t MinId;
    std::uint32_t MaxId;
    std::uint32_t StringBytes;
    std::uint32_t CopyCount = 0;
    std::uint32_t UnavailableRecords = 0;
    std::uint32_t EncryptedSections = 0;
    std::uint16_t Flags;
    std::vector<Wdc5Column> Columns;
    std::vector<Wdc5Section> Sections;
    std::vector<std::uint32_t> RecordIds;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> RecordCopies;
};

// Parses non-sparse WDC5 with external IDs or a verified inline ID layout.
// Throws std::runtime_error on unsupported or inconsistent input.
Wdc5Table ReadWdc5(std::span<std::uint8_t const> data);

// Validates available records in a strict readable prefix; encrypted tail sections
// are accounted for, but never treated as records that have been read.
Wdc5Table ReadWdc5Prefix(std::span<std::uint8_t const> data, std::size_t fileSize);

struct Wdc5SparseRecord
{
    std::uint32_t Id, SourceId, Offset;
    std::uint16_t Length;
};

struct Wdc5ItemSparseCatalog
{
    std::uint32_t TableHash, LayoutHash, DeclaredRecords, UnavailableRecords, EncryptedSections;
    std::uint32_t ReadableCopies, UnavailableCopies, DataStart, CatalogOffset, ExternalIdMismatches;
    std::vector<Wdc5SparseRecord> Records;
};

// Only the verified 71619 ItemSparse layout; variable records are not interpreted.
Wdc5ItemSparseCatalog ReadItemSparsePrefix(std::span<std::uint8_t const> data, std::size_t fileSize);

// Verify variable field boundaries and report necessary numeric fields only, without strings.
std::string DescribeItemSparseFields(std::span<std::uint8_t const> data, Wdc5ItemSparseCatalog const& catalog);

struct Wdc5MapReference
{
    std::uint32_t MapId;
    std::string Directory;
    std::int32_t WdtFileDataId;
};

// Only the verified Map.db2 layout (0xD43AFAC3) is accepted.
Wdc5MapReference ReadMapReference(std::span<std::uint8_t const> data, Wdc5Table const& table, std::uint32_t mapId);

struct Wdc5MapInventoryRow
{
    std::uint32_t MapId;
    std::optional<Wdc5MapReference> Reference;
    std::string Failure;
};

// Lists only validated readable records/copies. Never synthesizes encrypted or unavailable rows.
std::vector<Wdc5MapInventoryRow> ReadMapInventory(std::span<std::uint8_t const> data, Wdc5Table const& table);

// Diagnostic sample for explicitly verified 71619 catalogs.
std::string DescribeCatalog(std::span<std::uint8_t const> data, Wdc5Table const& table, std::uint32_t fileDataId);

struct Wdc5LiquidType
{
    std::uint32_t MaterialId;
    std::uint32_t SoundBank;
};

Wdc5LiquidType ReadLiquidType(std::span<std::uint8_t const> data, Wdc5Table const& table, std::uint32_t id);
std::uint32_t ReadLiquidMaterialFormat(std::span<std::uint8_t const> data, Wdc5Table const& table, std::uint32_t id);

std::uint32_t ReadLiquidMaterialFlags(std::span<std::uint8_t const> data, Wdc5Table const& table, std::uint32_t id);


struct Wdc5SuperDistrict
{
    std::uint32_t Id;
    std::int32_t ContentSetId;
    std::int32_t Unknown;
};

// Only fully readable 71619 Cfg_SuperDistrict layout 0x71CA0374. Unknown remains uninterpreted.
std::vector<Wdc5SuperDistrict> ReadSuperDistricts(std::span<std::uint8_t const> data, Wdc5Table const& table);

struct Wdc5CharBaseInfo
{
    std::uint32_t Id;
    std::uint8_t Race;
    std::uint8_t Class;
    std::int8_t OtherFactionRace;
};

// Complete verified 71619 catalog only. Existence of a row is not creation authorization.
std::vector<Wdc5CharBaseInfo> ReadCharBaseInfo(std::span<std::uint8_t const> data, Wdc5Table const& table);

struct Wdc5RaceCreation
{
    std::uint32_t Id;
    std::uint32_t Flags;
    std::int32_t FactionId;
    std::int32_t StartingLevel;
    std::int32_t PlayableRaceBit;
};

struct Wdc5ClassCreation
{
    std::uint32_t Id;
    std::uint32_t Flags;
    std::int32_t StartingLevel;
};

// Full catalog evidence only; flags do not authorize creating characters.
std::vector<Wdc5RaceCreation> ReadRaceCreation(std::span<std::uint8_t const> data, Wdc5Table const& table);
std::vector<Wdc5ClassCreation> ReadClassCreation(std::span<std::uint8_t const> data, Wdc5Table const& table);
