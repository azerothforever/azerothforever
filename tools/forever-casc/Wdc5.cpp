/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * AzerothForever bounded WDC5 reader.
 */

#include "Wdc5.h"
#include <algorithm>
#include <bit>
#include <cstddef>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace
{
using Bytes = std::span<std::uint8_t const>;
constexpr std::size_t HeaderSize = 204;
constexpr std::size_t SectionSize = 40;
constexpr std::size_t ColumnSize = 24;

void Require(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

Bytes Slice(Bytes file, std::size_t offset, std::uint64_t size)
{
    Require(offset <= file.size() && size <= file.size() - offset, "WDC5 range outside file");
    return file.subspan(offset, static_cast<std::size_t>(size));
}

std::uint64_t Read(Bytes file, std::size_t offset, std::size_t width)
{
    Bytes bytes = Slice(file, offset, width);
    std::uint64_t result = 0;
    for (std::size_t i = 0; i < width; ++i)
        result |= std::uint64_t(bytes[i]) << (8 * i);

    return result;
}

std::uint16_t U16(Bytes file, std::size_t offset)
{
    return static_cast<std::uint16_t>(Read(file, offset, 2));
}

std::uint32_t U32(Bytes file, std::size_t offset)
{
    return static_cast<std::uint32_t>(Read(file, offset, 4));
}

Bytes Take(Bytes file, std::size_t& pos, std::uint64_t count)
{
    Bytes bytes = Slice(file, pos, count);
    pos += bytes.size();
    return bytes;
}
}

static Wdc5Table ReadWdc5Impl(Bytes data, std::size_t fileSize, bool allowEncryptedTail)
{
    Bytes header = Slice(data, 0, HeaderSize);
    Require(U32(header, 0) == 0x35434457 && U32(header, 4) == 5, "expected WDC5 version 5");

    Wdc5Table table{};
    table.RecordCount = U32(header, 136);
    table.FieldCount = U32(header, 140);
    table.RecordSize = U32(header, 144);
    table.StringBytes = U32(header, 148);
    table.TableHash = U32(header, 152);
    table.LayoutHash = U32(header, 156);
    std::uint32_t const minId = U32(header, 160);
    std::uint32_t const maxId = U32(header, 164);
    table.Flags = U16(header, 172);
    table.TotalFieldCount = U32(header, 176);
    table.PackedOffset = U32(header, 180);
    std::uint32_t const parentCount = U32(header, 184);
    std::uint32_t const columnBytes = U32(header, 188);
    std::uint32_t const commonBytes = U32(header, 192);
    std::uint32_t const palletBytes = U32(header, 196);
    std::uint32_t const sectionCount = U32(header, 200);

    Require((table.Flags & 1) == 0, "sparse WDC5 records are not supported");
    Require(table.RecordSize && table.RecordCount && sectionCount, "empty WDC5 layout is not supported");
    Require(minId <= maxId && table.PackedOffset <= table.RecordSize, "invalid WDC5 header");
    Require(table.FieldCount && table.FieldCount <= table.TotalFieldCount, "invalid WDC5 field count");
    Require(parentCount <= 1, "unsupported WDC5 relationship count");
    Require(columnBytes == std::uint64_t(table.TotalFieldCount) * ColumnSize, "invalid WDC5 column metadata size");

    std::size_t pos = HeaderSize;
    Bytes sectionHeaders = Take(data, pos, std::uint64_t(sectionCount) * SectionSize);
    Take(data, pos, std::uint64_t(table.FieldCount) * 4);
    Bytes columns = Take(data, pos, columnBytes);
    std::uint64_t expectedPallet = 0;
    std::uint64_t expectedCommon = 0;

    for (std::size_t offset = 0; offset < columns.size(); offset += ColumnSize)
    {
        Wdc5Column column{ U16(columns, offset), U16(columns, offset + 2), U32(columns, offset + 4),
            U32(columns, offset + 8),
            { U32(columns, offset + 12), U32(columns, offset + 16), U32(columns, offset + 20) } };
        Require(column.Compression <= 5, "unknown WDC5 column compression");

        switch (column.Compression)
        {
            case 0:
            {
                Require(!column.ExtraBytes, "unexpected WDC5 uncompressed column data");
                Require(std::uint64_t(column.BitOffset) + column.BitSize <= std::uint64_t(table.RecordSize) * 8,
                    "uncompressed WDC5 field outside record");
                break;
            }
            case 2:
                Require(column.ExtraBytes % 8 == 0, "invalid WDC5 common values");
                expectedCommon += column.ExtraBytes;
                break;
            case 3:
                Require(column.ExtraBytes % 4 == 0, "invalid WDC5 pallet values");
                expectedPallet += column.ExtraBytes;
                break;
            case 4:
                Require(column.Parameters[2] && column.ExtraBytes % (std::uint64_t(column.Parameters[2]) * 4) == 0,
                    "invalid WDC5 pallet array");
                expectedPallet += column.ExtraBytes;
                break;
            default:
                Require(!column.ExtraBytes, "unexpected packed WDC5 column data");
                break;
        }

        if (column.Compression == 1 || column.Compression == 3 || column.Compression == 4 || column.Compression == 5)
        {
            Require(column.Parameters[1] <= 64, "invalid WDC5 packed bit width");
            Require(std::uint64_t(table.PackedOffset) * 8 + column.Parameters[0] + column.Parameters[1]
                <= std::uint64_t(table.RecordSize) * 8, "packed WDC5 field outside record");
        }

        table.Columns.push_back(column);
    }

    Require(palletBytes == expectedPallet && commonBytes == expectedCommon, "WDC5 additional column sizes disagree");
    // WDC5 stores scalar pallet, pallet-array and common blocks in separate runs.
    for (std::uint32_t type : {3U, 4U, 2U})
    {
        for (Wdc5Column& column : table.Columns)
        {
            if (column.Compression != type)
                continue;

            column.ExtraOffset = pos;
            Take(data, pos, column.ExtraBytes);
        }
    }

    std::uint64_t records = 0;
    std::uint64_t strings = 0;
    std::unordered_set<std::uint32_t> ids;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> copies;

    for (std::size_t offset = 0; offset < sectionHeaders.size(); offset += SectionSize)
    {
        Wdc5Section section{ U32(sectionHeaders, offset + 8), U32(sectionHeaders, offset + 12),
            U32(sectionHeaders, offset + 16), U32(sectionHeaders, offset + 24),
            U32(sectionHeaders, offset + 28), U32(sectionHeaders, offset + 36), Read(sectionHeaders, offset, 8) != 0 };
        Require(U32(sectionHeaders, offset + 32) == 0, "WDC5 sparse catalog is not supported");
        Require(section.Offset >= pos, "overlapping WDC5 section");
        Require(section.IdBytes == std::uint64_t(section.RecordCount) * 4, "WDC5 ID count does not match record count");

        std::uint64_t recordBytes = std::uint64_t(section.RecordCount) * table.RecordSize;
        Require(section.Offset <= fileSize && recordBytes <= fileSize - section.Offset,
            "WDC5 record section exceeds logical file");
        std::uint64_t remainderBytes = std::uint64_t(section.StringBytes) + section.IdBytes
            + std::uint64_t(section.CopyCount) * 8 + section.RelationBytes;
        Require(remainderBytes <= fileSize - section.Offset - recordBytes, "WDC5 section exceeds logical file");
        records += section.RecordCount;
        strings += section.StringBytes;
        table.Sections.push_back(section);

        pos = section.Offset;
        if (section.Encrypted)
        {
            Require(allowEncryptedTail, "encrypted WDC5 section is not supported");
            Require(section.Offset >= data.size(), "encrypted WDC5 range is not a trailing section");
            table.UnavailableRecords += section.RecordCount;
            ++table.EncryptedSections;
            pos += static_cast<std::size_t>(recordBytes + remainderBytes);
            continue;
        }

        Take(data, pos, recordBytes);
        Take(data, pos, section.StringBytes);
        Bytes sectionIds = Take(data, pos, section.IdBytes);
        Bytes copyTable = Take(data, pos, std::uint64_t(section.CopyCount) * 8);
        Bytes relations = Take(data, pos, section.RelationBytes);
        if (parentCount == 0)
            Require(relations.empty(), "unexpected WDC5 relationship data");
        else if (!relations.empty())
        {
            Require(relations.size() >= 12 && relations.size() == 12 + std::uint64_t(U32(relations, 0)) * 8,
                "invalid WDC5 relationship size");
            for (std::size_t relation = 12; relation < relations.size(); relation += 8)
                Require(U32(relations, relation + 4) < section.RecordCount, "relationship points outside WDC5 records");
        }

        for (std::size_t idOffset = 0; idOffset < sectionIds.size(); idOffset += 4)
        {
            std::uint32_t id = U32(sectionIds, idOffset);
            Require(id >= minId && id <= maxId && ids.insert(id).second, "invalid or duplicate WDC5 record ID");
            table.RecordIds.push_back(id);
        }

        for (std::size_t copyOffset = 0; copyOffset < copyTable.size(); copyOffset += 8)
            copies.emplace_back(U32(copyTable, copyOffset), U32(copyTable, copyOffset + 4));

    }

    Require(records == table.RecordCount && strings == table.StringBytes, "WDC5 section totals disagree with header");
    for (auto const& [newId, sourceId] : copies)
    {
        Require(ids.contains(sourceId), "WDC5 copy has no source record");
        Require(newId >= minId && newId <= maxId && ids.insert(newId).second, "invalid or duplicate WDC5 copy ID");
    }

    Require(pos == fileSize, "unexpected trailing WDC5 bytes");
    Require(!ids.empty(), "no readable WDC5 record IDs");
    table.CopyCount = static_cast<std::uint32_t>(copies.size());
    auto [minimum, maximum] = std::minmax_element(ids.begin(), ids.end());
    table.MinId = *minimum;
    table.MaxId = *maximum;
    return table;
}

Wdc5Table ReadWdc5(Bytes data)
{
    return ReadWdc5Impl(data, data.size(), false);
}

Wdc5Table ReadWdc5Prefix(Bytes data, std::size_t fileSize)
{
    Require(data.size() < fileSize, "expected an incomplete readable WDC5 prefix");
    return ReadWdc5Impl(data, fileSize, true);
}

namespace
{
std::uint32_t ReadBits(Bytes record, std::uint64_t offset, std::uint32_t width)
{
    Require(width <= 32 && offset + width <= std::uint64_t(record.size()) * 8, "invalid scalar WDC5 bit range");
    std::uint32_t result = 0;
    for (std::uint32_t bit = 0; bit < width; ++bit)
    {
        std::uint64_t index = offset + bit;
        result |= std::uint32_t((record[static_cast<std::size_t>(index / 8)] >> (index % 8)) & 1) << bit;
    }
    return result;
}

std::uint32_t ReadScalar32(Bytes data, Bytes record, Wdc5Table const& table, std::size_t field, std::uint32_t id)
{
    Wdc5Column const& column = table.Columns.at(field);
    if (column.Compression == 0)
    {
        Require(column.BitOffset % 8 == 0 && column.BitSize >= 32, "invalid direct WDC5 scalar");
        return U32(record, column.BitOffset / 8);
    }

    if (column.Compression == 2)
    {
        Bytes values = Slice(data, column.ExtraOffset, column.ExtraBytes);
        for (std::size_t offset = 0; offset < values.size(); offset += 8)
            if (U32(values, offset) == id)
                return U32(values, offset + 4);

        return column.Parameters[0];
    }

    Require(column.Compression == 1 || column.Compression == 3 || column.Compression == 5,
        "unsupported WDC5 scalar compression");
    std::uint32_t value = ReadBits(record, std::uint64_t(table.PackedOffset) * 8 + column.Parameters[0],
        column.Parameters[1]);
    if (column.Compression == 3)
    {
        Bytes pallet = Slice(data, column.ExtraOffset, column.ExtraBytes);
        Require(value < pallet.size() / 4, "WDC5 pallet index outside table");
        return U32(pallet, std::size_t(value) * 4);
    }

    if (column.Compression == 5)
    {
        std::uint32_t width = column.Parameters[1];
        Require(width > 0, "invalid WDC5 signed scalar width");
        if (width < 32 && (value & (std::uint32_t(1) << (width - 1))))
            value |= ~((std::uint32_t(1) << width) - 1);
    }

    return value;
}
}

Wdc5MapReference ReadMapReference(Bytes data, Wdc5Table const& table, std::uint32_t mapId)
{
    Require(table.LayoutHash == 0xD43AFAC3 && table.FieldCount == 26 && table.Columns.size() == 26,
        "unverified Map.db2 layout");
    auto found = std::find(table.RecordIds.begin(), table.RecordIds.end(), mapId);
    Require(found != table.RecordIds.end(), "requested map not in readable WDC5 records");
    std::uint32_t index = static_cast<std::uint32_t>(found - table.RecordIds.begin());
    std::uint32_t priorRecords = 0;
    Bytes record;
    for (Wdc5Section const& section : table.Sections)
    {
        if (section.Encrypted)
            break; // ponytail: readable-prefix parser accepts only trailing encrypted sections.

        if (index - priorRecords < section.RecordCount)
        {
            std::size_t offset = section.Offset + std::size_t(index - priorRecords) * table.RecordSize;
            record = Slice(data, offset, table.RecordSize);
            break;
        }

        priorRecords += section.RecordCount;
    }

    Require(!record.empty(), "map record is unavailable");
    Wdc5Column const& directory = table.Columns[0];
    Require(directory.Compression == 0 && directory.BitOffset % 8 == 0,
        "unsupported Map Directory offset representation");
    std::uint32_t relative = ReadScalar32(data, record, table, 0, mapId);
    Require(relative != 0, "Map Directory is empty");

    // WDC5 string offsets are relative to the field in the concatenated record/string address space.
    std::uint64_t const stringStart = std::uint64_t(table.RecordCount) * table.RecordSize;
    std::uint64_t const target = std::uint64_t(index) * table.RecordSize + directory.BitOffset / 8 + relative;
    Require(target >= stringStart && target < stringStart + table.StringBytes,
        "Map Directory offset outside string table");
    std::uint64_t localString = target - stringStart;
    std::string name;
    for (Wdc5Section const& section : table.Sections)
    {
        if (localString < section.StringBytes)
        {
            Require(!section.Encrypted, "Map Directory points to encrypted strings");
            std::size_t start = section.Offset + std::size_t(section.RecordCount) * table.RecordSize;
            Bytes strings = Slice(data, start, section.StringBytes);
            auto first = strings.begin() + static_cast<std::size_t>(localString);
            auto last = std::find(first, strings.end(), 0);
            Require(last != strings.end() && first != last, "Map Directory is unterminated or empty");
            name.assign(first, last);
            break;
        }

        localString -= section.StringBytes;
    }

    Require(!name.empty(), "Map Directory not readable");
    std::int32_t wdt = std::bit_cast<std::int32_t>(ReadScalar32(data, record, table, 21, mapId));
    return { mapId, std::move(name), wdt };
}
