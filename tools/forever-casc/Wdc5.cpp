/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * AzerothForever bounded WDC5 reader.
 */

#include "Wdc5.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace
{
using Bytes = std::span<std::uint8_t const>;
constexpr std::size_t HeaderSize = 204;
constexpr std::size_t SectionSize = 40;
constexpr std::size_t ColumnSize = 24;

std::uint32_t ReadBits(Bytes record, std::uint64_t offset, std::uint32_t width);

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
    std::uint16_t const indexField = U16(header, 174);
    table.TotalFieldCount = U32(header, 176);
    table.PackedOffset = U32(header, 180);
    std::uint32_t const parentCount = U32(header, 184);
    std::uint32_t const columnBytes = U32(header, 188);
    std::uint32_t const commonBytes = U32(header, 192);
    std::uint32_t const palletBytes = U32(header, 196);
    std::uint32_t const sectionCount = U32(header, 200);
    bool const inlineClassId = table.LayoutHash == 0xAFC9B0C2 && table.FieldCount == 43 && indexField == 29;
    unsigned const verifiedIdBits =
        table.TableHash == 0x49349C6E && table.LayoutHash == 0x03FAB755 && table.FieldCount == 17 && indexField == 2 ? 10 :
        table.TableHash == 0x2FB7905B && table.LayoutHash == 0xDCC2A86E && table.FieldCount == 13 && indexField == 1 ? 15 :
        table.TableHash == 0x681D0F3D && table.LayoutHash == 0x9559C358 && table.FieldCount == 11 && indexField == 1 ? 18 :
        table.TableHash == 0xBFDAF9F1 && table.LayoutHash == 0x7275F5F6 && table.FieldCount == 28 && indexField == 0 ? 19 :
        table.TableHash == 0x13C403A5 && table.LayoutHash == 0x44BD453C && table.FieldCount == 14 && indexField == 3 ? 21 :
        table.TableHash == 0xB53DC9D6 && table.LayoutHash == 0x6763217C && table.FieldCount == 15 && indexField == 5 ? 13 :
        table.TableHash == 0xFF4446F6 && table.LayoutHash == 0x224F7EA0 && table.FieldCount == 18 && indexField == 2 ? 17 : 0;
    bool const inlineId = inlineClassId || verifiedIdBits;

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
        Require(inlineId ? section.IdBytes == 0 : section.IdBytes == std::uint64_t(section.RecordCount) * 4,
            "WDC5 ID mode does not match a verified record layout");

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

        Bytes rawRecords = Take(data, pos, recordBytes);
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

        for (std::size_t recordIndex = 0; recordIndex < section.RecordCount; ++recordIndex)
        {
            std::uint32_t id = 0;
            if (inlineId)
            {
                Wdc5Column const& column = table.Columns.at(indexField);
                Bytes record = Slice(rawRecords, recordIndex * table.RecordSize, table.RecordSize);
                if (inlineClassId && column.Compression == 0)
                {
                    Require(column.BitSize == 8 && column.BitOffset % 8 == 0, "invalid inline class ID field");
                    id = static_cast<std::uint32_t>(Read(record, column.BitOffset / 8, 1));
                }
                else
                {
                    if (inlineClassId)
                    {
                        Require(column.Compression == 1 || column.Compression == 5,
                            "unsupported inline class ID compression");
                        Require(column.Parameters[1] > 0 && column.Parameters[1] <= 8, "invalid inline class ID width");
                    }
                    else
                        Require(column.Compression == 5 && column.Parameters[1] == verifiedIdBits,
                            "unverified inline ID compression/width");

                    id = ReadBits(record, std::uint64_t(table.PackedOffset) * 8 + column.Parameters[0],
                        column.Parameters[1]);
                    if (column.Compression == 5)
                        Require(id < (1U << (column.Parameters[1] - 1)), "negative inline WDC5 ID");
                }
            }
            else
                id = U32(sectionIds, recordIndex * 4);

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
    table.RecordCopies = std::move(copies);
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

Wdc5ItemSparseCatalog ReadItemSparsePrefix(Bytes data, std::size_t fileSize)
{
    Require(data.size() < fileSize && fileSize <= 16 * 1024 * 1024, "invalid ItemSparse prefix or size");
    auto header = Slice(data, 0, HeaderSize);
    Require(U32(header, 0) == 0x35434457 && U32(header, 4) == 5 &&
        U32(header, 140) == 68 && U32(header, 144) == 308 && U32(header, 148) == 0 &&
        U32(header, 152) == 0x919BE54E && U32(header, 156) == 0x6FCC3191 && U32(header, 172) == 5 &&
        U32(header, 176) == 68 && U32(header, 180) == 307 && U32(header, 184) == 0 &&
        U32(header, 188) == 68 * ColumnSize && U32(header, 192) == 0 && U32(header, 196) == 0,
        "unverified ItemSparse header layout");

    Wdc5ItemSparseCatalog catalog{};
    catalog.TableHash = U32(header, 152);
    catalog.LayoutHash = U32(header, 156);
    catalog.DeclaredRecords = U32(header, 136);
    auto minId = U32(header, 160), maxId = U32(header, 164), sectionCount = U32(header, 200);
    Require(catalog.DeclaredRecords > 0 && catalog.DeclaredRecords <= 65536 &&
        minId <= maxId && sectionCount >= 2 && sectionCount <= 64, "invalid ItemSparse catalog bounds");

    std::size_t pos = HeaderSize;
    auto sections = Take(data, pos, std::uint64_t(sectionCount) * SectionSize);
    Take(data, pos, 68 * 4);
    auto columns = Take(data, pos, 68 * ColumnSize);
    for (std::size_t i = 0; i < columns.size(); i += ColumnSize)
        Require(U32(columns, i + 4) == 0 && U32(columns, i + 8) == 0, "unexpected ItemSparse compression");

    // The unencrypted metadata lists unavailable record IDs; only skip their bounded size, never use them.
    for (std::size_t i = 0; i < sections.size(); i += SectionSize)
    {
        if (!Read(sections, i, 8))
            continue;

        auto count = U32(data, pos);
        pos += 4;
        Require(count <= std::uint64_t(U32(sections, i + 12)) + U32(sections, i + 36),
            "ItemSparse encrypted ID metadata exceeds declaration");
        Take(data, pos, std::uint64_t(count) * 4);
    }

    std::uint32_t readableCount = 0;
    std::uint64_t totalRecords = 0;
    for (std::size_t i = 0; i < sections.size(); i += SectionSize)
    {
        bool encrypted = Read(sections, i, 8) != 0;
        auto offset = U32(sections, i + 8), count = U32(sections, i + 12);
        auto directory = U32(sections, i + 20), idBytes = U32(sections, i + 24);
        auto copies = U32(sections, i + 36);
        Require(encrypted == (i != 0) && count && count <= catalog.DeclaredRecords &&
            U32(sections, i + 16) == 0 && idBytes == std::uint64_t(count) * 4 &&
            U32(sections, i + 28) == 0 && U32(sections, i + 32) == count &&
            copies <= 65536 && offset == pos && offset < directory && directory <= fileSize,
            "invalid ItemSparse section metadata");
        std::uint64_t end = std::uint64_t(directory) + std::uint64_t(count) * 10 +
            std::uint64_t(copies) * 8 + idBytes;
        Require(end <= fileSize, "ItemSparse section outside logical file");
        totalRecords += count;
        pos = static_cast<std::size_t>(end);

        if (encrypted)
        {
            Require(offset >= data.size(), "ItemSparse encrypted section in readable prefix");
            catalog.UnavailableRecords += count;
            catalog.UnavailableCopies += copies;
            ++catalog.EncryptedSections;
            continue;
        }

        Require(end == data.size(), "ItemSparse readable catalog boundary differs");
        catalog.ReadableCopies = copies;
        catalog.DataStart = offset;
        catalog.CatalogOffset = directory;
        readableCount = count;
    }

    Require(totalRecords == catalog.DeclaredRecords && pos == fileSize && readableCount &&
        std::uint64_t(readableCount) + catalog.ReadableCopies <= 65536, "ItemSparse coverage differs");

    pos = catalog.CatalogOffset;
    auto ids = Take(data, pos, std::uint64_t(readableCount) * 4);
    auto copies = Take(data, pos, std::uint64_t(catalog.ReadableCopies) * 8);
    auto entries = Take(data, pos, std::uint64_t(readableCount) * 6);
    auto externalIds = Take(data, pos, std::uint64_t(readableCount) * 4);
    Require(pos == data.size(), "unexpected ItemSparse catalog tail");

    std::unordered_map<std::uint32_t, std::size_t> sources;
    catalog.Records.reserve(readableCount + catalog.ReadableCopies);
    for (std::uint32_t i = 0; i < readableCount; ++i)
    {
        auto id = U32(ids, std::size_t(i) * 4);
        auto offset = U32(entries, std::size_t(i) * 6);
        auto length = U16(entries, std::size_t(i) * 6 + 4);
        Require(id && id >= minId && id <= maxId && sources.emplace(id, catalog.Records.size()).second,
            "invalid or duplicate ItemSparse catalog ID");
        Require(length && length <= 8192 && offset >= catalog.DataStart &&
            std::uint64_t(offset) + length <= catalog.CatalogOffset, "ItemSparse record outside data range");
        if (U32(externalIds, std::size_t(i) * 4) != id)
            ++catalog.ExternalIdMismatches;

        catalog.Records.push_back({id, id, offset, length});
    }

    Require(catalog.ExternalIdMismatches == 0, "ItemSparse external ID table differs");

    auto ordered = catalog.Records;
    std::sort(ordered.begin(), ordered.end(),
        [](Wdc5SparseRecord const& a, Wdc5SparseRecord const& b) { return a.Offset < b.Offset; });
    std::uint64_t recordEnd = catalog.DataStart;
    for (auto const& row : ordered)
    {
        Require(row.Offset == recordEnd, "ItemSparse records overlap or have gaps");
        recordEnd += row.Length;
    }

    Require(recordEnd == catalog.CatalogOffset, "ItemSparse record coverage differs");
    std::unordered_set<std::uint32_t> copyIds;
    for (std::size_t i = 0; i < copies.size(); i += 8)
    {
        auto id = U32(copies, i), source = U32(copies, i + 4);
        auto found = sources.find(source);
        Require(id && id >= minId && id <= maxId && !sources.contains(id) && copyIds.insert(id).second &&
            found != sources.end(), "invalid duplicate or unavailable ItemSparse copy");
        auto row = catalog.Records[found->second];
        catalog.Records.push_back({id, source, row.Offset, row.Length});
    }

    return catalog;
}

std::string DescribeItemSparseFields(Bytes data, Wdc5ItemSparseCatalog const& catalog)
{
    Require(catalog.TableHash == 0x919BE54E && catalog.LayoutHash == 0x6FCC3191 &&
        !catalog.Records.empty() && catalog.Records.size() <= 65536, "unverified ItemSparse fields catalog");
    auto sectionCount = U32(data, 200);
    Require(sectionCount >= 2 && sectionCount <= 64, "invalid ItemSparse field metadata section count");
    auto fields = Slice(data, HeaderSize + sectionCount * SectionSize, 68 * 4);
    std::array<std::size_t, 68> offsets{};
    std::size_t numericBytes = 0;
    for (std::size_t i = 0; i < offsets.size(); ++i)
    {
        auto unused = std::bit_cast<std::int16_t>(U16(fields, i * 4));
        if (i < 5)
        {
            Require(unused == 0 || unused == 24, "unverified ItemSparse string width metadata");
            continue;
        }

        unsigned expected = i < 35 ? 4 : i < 52 ? 2 : 1;
        if (unused != 32 - int(expected) * 8)
            throw std::runtime_error("ItemSparse field width differs: field=" + std::to_string(i) +
                " unusedBits=" + std::to_string(unused));

        std::size_t slots = i == 14 || i == 15 || i == 16 ? 10 : i == 21 || i == 42 ? 2 :
            i == 27 ? 5 : i == 55 ? 3 : 1;
        offsets[i] = numericBytes;
        numericBytes += expected * slots;
    }

    Require(numericBytes == 302, "unverified ItemSparse numeric width");
    std::ostringstream out;
    out << "item_sparse_fields string_fields=5 numeric_bytes=" << numericBytes << '\n';
    std::unordered_map<std::uint32_t, std::string> sources;
    for (auto const& entry : catalog.Records)
    {
        if (entry.Id != entry.SourceId)
        {
            auto source = sources.find(entry.SourceId);
            Require(source != sources.end(), "ItemSparse field copy source unavailable");
            out << "itemSparseFieldsID=" << entry.Id << " source=" << entry.SourceId << source->second << '\n';
            continue;
        }

        Require(entry.Offset >= catalog.DataStart && std::uint64_t(entry.Offset) + entry.Length <= catalog.CatalogOffset &&
            entry.Length >= numericBytes + 5, "ItemSparse field record outside data range");
        auto record = Slice(data, entry.Offset, entry.Length);
        auto stringArea = record.first(record.size() - numericBytes);
        std::size_t cursor = 0;
        std::array<std::size_t, 5> lengths{};
        for (auto& length : lengths)
        {
            auto first = stringArea.begin() + cursor;
            auto terminator = std::find(first, stringArea.end(), 0);
            Require(terminator != stringArea.end(), "unterminated ItemSparse string");
            length = static_cast<std::size_t>(terminator - first);
            cursor += length + 1;
        }

        auto padding = record.size() - cursor - numericBytes;
        if (padding > 3 || !std::all_of(record.end() - padding, record.end(),
                [](std::uint8_t value) { return value == 0; }))
            throw std::runtime_error("ItemSparse field tail differs: id=" + std::to_string(entry.Id) +
                " bytes=" + std::to_string(record.size()) + " stringBytes=" + std::to_string(cursor) +
                " padding=" + std::to_string(padding));

        auto numeric = Slice(record, cursor, numericBytes);
        auto u32 = [&](std::size_t index) { return U32(numeric, offsets[index]); };
        auto i32 = [&](std::size_t index) { return std::bit_cast<std::int32_t>(u32(index)); };
        auto u16 = [&](std::size_t index) { return U16(numeric, offsets[index]); };
        auto u8 = [&](std::size_t index) { return unsigned(numeric[offsets[index]]); };
        auto i8 = [&](std::size_t index)
        {
            return int(std::bit_cast<std::int8_t>(numeric[offsets[index]]));
        };
        std::ostringstream values;
        values << " strings=" << lengths[0] << ',' << lengths[1] << ',' << lengths[2] << ',' << lengths[3]
            << ',' << lengths[4] << " padding=" << padding << " stack=" << i32(17) << " maxCount=" << i32(18)
            << " startQuest=" << i32(11) << " requiredAbility=" << u32(20)
            << " race0=" << u32(21) << " race1=" << U32(numeric, offsets[21] + 4)
            << " skillRank=" << u16(48) << " skill=" << u16(49) << " itemLevel=" << u16(50)
            << " classMask=" << u16(51) << " bonding=" << u8(59) << " slots=" << u8(61)
            << " requiredLevel=" << i8(64) << " inventory=" << i8(65) << " quality=" << i8(66);
        auto [source, inserted] = sources.emplace(entry.Id, values.str());
        Require(entry.Id && inserted, "duplicate ItemSparse field source");
        out << "itemSparseFieldsID=" << entry.Id << " source=" << entry.SourceId << source->second << '\n';
    }

    return out.str();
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

std::uint32_t ReadScalar32(Bytes data, Bytes record, Wdc5Table const& table, std::size_t field,
    std::uint32_t id, std::size_t width = 4)
{
    Wdc5Column const& column = table.Columns.at(field);
    if (column.Compression == 0)
    {
        Require(width <= 4 && column.BitOffset % 8 == 0 && column.BitSize >= width * 8, "invalid direct WDC5 scalar");
        return static_cast<std::uint32_t>(Read(record, column.BitOffset / 8, width));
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

namespace
{
struct RecordView
{
    std::uint32_t Index;
    Bytes Record;
    std::uint32_t SourceId;
};

RecordView FindRecord(Bytes data, Wdc5Table const& table, std::uint32_t id)
{
    // Copies inherit the source row; resolve only relationships already validated by the reader.
    auto found = std::find(table.RecordIds.begin(), table.RecordIds.end(), id);
    for (std::size_t depth = 0; found == table.RecordIds.end() && depth < table.RecordCopies.size(); ++depth)
    {
        auto copy = std::find_if(table.RecordCopies.begin(), table.RecordCopies.end(),
            [id](auto const& entry) { return entry.first == id; });
        if (copy == table.RecordCopies.end())
            break;

        id = copy->second;
        found = std::find(table.RecordIds.begin(), table.RecordIds.end(), id);
    }

    Require(found != table.RecordIds.end(), "requested record not in readable WDC5 records");
    std::uint32_t index = static_cast<std::uint32_t>(found - table.RecordIds.begin());
    std::uint32_t priorRecords = 0;
    for (Wdc5Section const& section : table.Sections)
    {
        if (section.Encrypted)
            break; // ponytail: readable-prefix parser accepts only trailing encrypted sections.

        if (index - priorRecords < section.RecordCount)
        {
            std::size_t offset = section.Offset + std::size_t(index - priorRecords) * table.RecordSize;
            return {index, Slice(data, offset, table.RecordSize), id};
        }

        priorRecords += section.RecordCount;
    }

    throw std::runtime_error("record is unavailable");
}

std::string ReadString(Bytes data, Wdc5Table const& table, RecordView view, std::size_t field, std::uint32_t id,
    bool allowEmpty = false)
{
    Wdc5Column const& column = table.Columns.at(field);
    Require(column.Compression == 0 && column.BitOffset % 8 == 0, "unsupported string offset representation");
    std::uint32_t relative = ReadScalar32(data, view.Record, table, field, id);
    if (allowEmpty && relative == 0)
        return {};

    Require(relative != 0, "requested string is empty");

    std::uint64_t const stringStart = std::uint64_t(table.RecordCount) * table.RecordSize;
    std::uint64_t const target = std::uint64_t(view.Index) * table.RecordSize + column.BitOffset / 8 + relative;
    Require(target >= stringStart && target < stringStart + table.StringBytes, "string offset outside table");
    std::uint64_t localString = target - stringStart;
    for (Wdc5Section const& section : table.Sections)
    {
        if (localString < section.StringBytes)
        {
            Require(!section.Encrypted, "string points to encrypted section");
            std::size_t start = section.Offset + std::size_t(section.RecordCount) * table.RecordSize;
            Bytes strings = Slice(data, start, section.StringBytes);
            auto first = strings.begin() + static_cast<std::size_t>(localString);
            auto last = std::find(first, strings.end(), 0);
            Require(last != strings.end() && (allowEmpty || first != last), "unterminated or empty WDC5 string");
            return std::string(first, last);
        }

        localString -= section.StringBytes;
    }

    throw std::runtime_error("WDC5 string not readable");
}
}

Wdc5MapReference ReadMapReference(Bytes data, Wdc5Table const& table, std::uint32_t mapId)
{
    Require(table.LayoutHash == 0xD43AFAC3 && table.FieldCount == 26 && table.Columns.size() == 26,
        "unverified Map.db2 layout");
    RecordView record = FindRecord(data, table, mapId);
    std::string directory = ReadString(data, table, record, 0, mapId);
    std::int32_t wdt = std::bit_cast<std::int32_t>(ReadScalar32(data, record.Record, table, 21, mapId));
    return { mapId, std::move(directory), wdt };
}

std::vector<Wdc5MapInventoryRow> ReadMapInventory(Bytes data, Wdc5Table const& table)
{
    Require(table.TableHash == 0xBD84CD62 && table.LayoutHash == 0xD43AFAC3 &&
        table.FieldCount == 26 && table.Columns.size() == 26,
        "unverified Map.db2 inventory layout");
    Require(table.RecordIds.size() + table.RecordCopies.size() <= 8192, "Map inventory exceeds bound");
    std::vector<std::uint32_t> ids = table.RecordIds;
    for (auto const& [id, source] : table.RecordCopies)
        ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    Require(std::adjacent_find(ids.begin(), ids.end()) == ids.end(), "duplicate Map inventory ID");
    std::vector<Wdc5MapInventoryRow> result;
    result.reserve(ids.size());
    for (auto id : ids)
    {
        try { result.push_back({id, ReadMapReference(data, table, id), {}}); }
        catch (std::runtime_error const& error) { result.push_back({id, {}, error.what()}); }
    }
    return result;
}

std::vector<Wdc5SuperDistrict> ReadSuperDistricts(Bytes data, Wdc5Table const& table)
{
    Require(table.TableHash == 0xFFD9D676 && table.LayoutHash == 0x71CA0374 &&
        table.FieldCount == 2 && table.TotalFieldCount == 2 && table.Columns.size() == 2,
        "unverified Cfg_SuperDistrict layout");
    Require(!table.UnavailableRecords && !table.EncryptedSections && !table.CopyCount &&
        table.RecordCount == table.RecordIds.size() && !table.RecordIds.empty() && table.RecordIds.size() <= 128,
        "incomplete or unsupported Cfg_SuperDistrict rows");

    std::vector<Wdc5SuperDistrict> result;
    result.reserve(table.RecordIds.size());
    for (std::uint32_t id : table.RecordIds)
    {
        RecordView record = FindRecord(data, table, id);
        result.push_back({id,
            std::bit_cast<std::int32_t>(ReadScalar32(data, record.Record, table, 0, record.SourceId)),
            std::bit_cast<std::int32_t>(ReadScalar32(data, record.Record, table, 1, record.SourceId))});
    }
    std::sort(result.begin(), result.end(), [](auto const& a, auto const& b) { return a.Id < b.Id; });
    return result;
}

namespace
{
std::vector<std::uint32_t> ReadableCatalogIds(Wdc5Table const& table, std::uint32_t hash,
    std::uint32_t layout, std::uint32_t fields, std::size_t limit)
{
    Require(table.TableHash == hash && table.LayoutHash == layout && table.FieldCount == fields &&
        table.Columns.size() == fields, "unverified catalog layout");
    Require(table.RecordCount == table.RecordIds.size() + table.UnavailableRecords &&
        table.CopyCount == table.RecordCopies.size() && table.RecordIds.size() + table.RecordCopies.size() <= limit,
        "incomplete catalog metadata");
    std::vector<std::uint32_t> ids = table.RecordIds;
    for (auto const& [id, source] : table.RecordCopies)
        ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    Require(std::adjacent_find(ids.begin(), ids.end()) == ids.end(), "duplicate catalog id");
    return ids;
}

std::vector<std::uint32_t> CompleteCatalogIds(Wdc5Table const& table, std::uint32_t hash,
    std::uint32_t layout, std::uint32_t fields, std::size_t limit = 2048)
{
    Require(!table.EncryptedSections && !table.UnavailableRecords, "incomplete catalog metadata");
    return ReadableCatalogIds(table, hash, layout, fields, limit);
}
}

std::vector<Wdc5CharBaseInfo> ReadCharBaseInfo(Bytes data, Wdc5Table const& table)
{
    auto ids = CompleteCatalogIds(table, 0x3067A8F8, 0xFEC46FB7, 3);
    Require(!ids.empty(), "empty CharBaseInfo catalog");
    std::vector<Wdc5CharBaseInfo> rows;
    std::unordered_set<std::uint32_t> combinations;
    for (auto id : ids)
    {
        auto record = FindRecord(data, table, id);
        auto race = ReadScalar32(data, record.Record, table, 0, record.SourceId, 1);
        auto cls = ReadScalar32(data, record.Record, table, 1, record.SourceId, 1);
        auto other = ReadScalar32(data, record.Record, table, 2, record.SourceId, 1);
        Require(race > 0 && race <= 127 && cls > 0 && cls <= 127 &&
            (other <= 255 || other >= 0xFFFFFF80U), "CharBaseInfo signed byte out of range");
        Require(combinations.insert((race << 8) | cls).second, "duplicate CharBaseInfo race/class");
        rows.push_back({id, static_cast<std::uint8_t>(race), static_cast<std::uint8_t>(cls),
            std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(other))});
    }
    return rows;
}

std::vector<Wdc5RaceCreation> ReadRaceCreation(Bytes data, Wdc5Table const& table)
{
    std::vector<Wdc5RaceCreation> rows;
    for (auto id : CompleteCatalogIds(table, 0x53F1783C, 0x4F44C796, 51))
    {
        auto record = FindRecord(data, table, id);
        auto read = [&](std::size_t field) { return ReadScalar32(data, record.Record, table, field, record.SourceId); };
        rows.push_back({id, read(15), std::bit_cast<std::int32_t>(read(16)),
            std::bit_cast<std::int32_t>(read(26)), std::bit_cast<std::int32_t>(read(28))});
    }
    return rows;
}

std::vector<Wdc5ClassCreation> ReadClassCreation(Bytes data, Wdc5Table const& table)
{
    std::vector<Wdc5ClassCreation> rows;
    for (auto id : CompleteCatalogIds(table, 0xF5889D8C, 0xAFC9B0C2, 43))
    {
        auto record = FindRecord(data, table, id);
        auto flags = ReadScalar32(data, record.Record, table, 14, record.SourceId);
        auto level = ReadScalar32(data, record.Record, table, 15, record.SourceId);
        rows.push_back({id, flags, std::bit_cast<std::int32_t>(level)});
    }
    return rows;
}

namespace
{
template<std::size_t N>
std::array<std::uint32_t, N> ReadPalletArray32(Bytes data, Bytes record, Wdc5Table const& table, std::size_t field)
{
    auto const& column = table.Columns.at(field);
    constexpr std::size_t bytes = N * 4;
    Require(column.Compression == 4 && column.Parameters[2] == N &&
        column.Parameters[1] > 0 && column.Parameters[1] <= 32 && column.ExtraBytes % bytes == 0,
        "unverified fixed pallet array");
    auto index = ReadBits(record, std::uint64_t(table.PackedOffset) * 8 + column.Parameters[0], column.Parameters[1]);
    auto pallet = Slice(data, column.ExtraOffset, column.ExtraBytes);
    Require(index < pallet.size() / bytes, "pallet array index outside table");
    std::array<std::uint32_t, N> values{};
    for (std::size_t i = 0; i < N; ++i)
        values[i] = U32(pallet, std::size_t(index) * bytes + i * 4);

    return values;
}

template<std::size_t N>
std::array<std::uint32_t, N> ReadDirectFloatArray(Bytes record, Wdc5Column const& column)
{
    Require(column.Compression == 0 && column.BitOffset % 8 == 0 && column.BitSize == N * 32,
        "unverified direct float array");
    std::array<std::uint32_t, N> values{};
    for (std::size_t i = 0; i < N; ++i)
    {
        values[i] = U32(record, column.BitOffset / 8 + i * 4);
        Require(std::isfinite(std::bit_cast<float>(values[i])), "nonfinite catalog array");
    }
    return values;
}

std::vector<std::uint32_t> ReadSectionParents(Bytes data, Wdc5Table const& table, Wdc5Section const& section)
{
    Require(!section.Encrypted && U32(data, 184) == 1, "unverified catalog relationship layout");
    auto offset = std::uint64_t(section.Offset) + std::uint64_t(section.RecordCount) * table.RecordSize +
        section.StringBytes + section.IdBytes + std::uint64_t(section.CopyCount) * 8;
    Require(offset <= data.size() && section.RelationBytes == 12 + std::uint64_t(section.RecordCount) * 8,
        "incomplete catalog parent relationship");
    auto relations = Slice(data, static_cast<std::size_t>(offset), section.RelationBytes);
    Require(U32(relations, 0) == section.RecordCount, "catalog relation count differs");
    std::vector<std::uint32_t> owners(section.RecordCount);
    std::vector<bool> seen(section.RecordCount, false);
    for (std::size_t i = 12; i < relations.size(); i += 8)
    {
        auto index = U32(relations, i + 4);
        Require(index < seen.size() && !seen[index], "invalid duplicate catalog relation index");
        seen[index] = true;
        owners[index] = U32(relations, i);
    }
    auto [minimum, maximum] = std::minmax_element(owners.begin(), owners.end());
    Require(minimum != owners.end() && *minimum == U32(relations, 4) && *maximum == U32(relations, 8),
        "catalog parent relation bounds differ");
    return owners;
}

std::vector<std::uint32_t> ReadGameObjectOwners(Bytes data, Wdc5Table const& table)
{
    Require(table.Sections.size() == 1 && !table.CopyCount, "unverified GameObjects relationship layout");
    return ReadSectionParents(data, table, table.Sections.front());
}

Wdc5Section const& SingleReadableSection(Wdc5Table const& table)
{
    Require(!table.Sections.empty() && !table.Sections.front().Encrypted &&
        table.Sections.front().RecordCount == table.RecordIds.size() &&
        table.Sections.front().CopyCount == table.CopyCount &&
        std::all_of(table.Sections.begin() + 1, table.Sections.end(),
            [](Wdc5Section const& section) { return section.Encrypted; }),
        "unverified catalog readable section coverage");
    return table.Sections.front();
}

RecordView SectionRecord(Bytes data, Wdc5Table const& table, Wdc5Section const& section, std::uint32_t index)
{
    Require(index < section.RecordCount, "catalog record outside section");
    auto offset = std::size_t(section.Offset) + std::size_t(index) * table.RecordSize;
    return {index, Slice(data, offset, table.RecordSize), table.RecordIds.at(index)};
}

std::int32_t SignedCatalogShort(std::uint32_t value)
{
    Require(value <= 65535 || value >= 0xFFFF8000U, "catalog signed short outside range");
    return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(value));
}

void DescribeSpellName(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)ReadableCatalogIds(table, 0x46C66698, 0x782EE721, 1, 65536);
    auto const& section = SingleReadableSection(table);
    Require(table.RecordSize == 4 && table.PackedOffset == 4 && section.RelationBytes == 0 &&
        section.IdBytes == std::uint64_t(section.RecordCount) * 4 && table.Columns[0].BitSize == 32,
        "unverified SpellName record layout");
    std::unordered_map<std::uint32_t, std::size_t> lengths;
    lengths.reserve(table.RecordIds.size());
    for (std::uint32_t index = 0; index < section.RecordCount; ++index)
    {
        auto row = SectionRecord(data, table, section, index);
        auto length = ReadString(data, table, row, 0, row.SourceId, true).size();
        Require(length <= 512 && row.SourceId && lengths.emplace(row.SourceId, length).second,
            "invalid SpellName record");
        out << "spellNameID=" << row.SourceId << " source=" << row.SourceId << " nameBytes=" << length << '\n';
    }

    for (auto const& [id, source] : table.RecordCopies)
    {
        auto const found = lengths.find(source);
        Require(id && found != lengths.end(), "SpellName copy source unavailable");
        out << "spellNameID=" << id << " source=" << source << " nameBytes=" << found->second << '\n';
    }
}

void DescribeSpellEffect(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)ReadableCatalogIds(table, 0xF04238A5, 0x5362E3D4, 29, 65536);
    auto const& section = SingleReadableSection(table);
    Require(!table.CopyCount && table.RecordSize == 26 && table.PackedOffset == 2 &&
        section.IdBytes == std::uint64_t(section.RecordCount) * 4, "unverified SpellEffect record layout");
    auto parents = ReadSectionParents(data, table, section);
    for (std::uint32_t index = 0; index < section.RecordCount; ++index)
    {
        auto row = SectionRecord(data, table, section, index);
        auto scalar = [&](std::size_t field, std::size_t width = 4)
        {
            return ReadScalar32(data, row.Record, table, field, row.SourceId, width);
        };
        Require(row.SourceId && parents[index], "invalid SpellEffect record identity");
        out << "spellEffectID=" << row.SourceId << " spell=" << parents[index]
            << " index=" << std::bit_cast<std::int32_t>(scalar(2))
            << " difficulty=" << SignedCatalogShort(scalar(1, 2))
            << " effect=" << scalar(3) << " aura=" << SignedCatalogShort(scalar(0, 2))
            << " trigger=" << std::bit_cast<std::int32_t>(scalar(15)) << '\n';
    }
}

void DescribeSkillLine(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)CompleteCatalogIds(table, 0xB53DC9D6, 0x6763217C, 15, 2048);
    auto const& section = SingleReadableSection(table);
    Require(table.RecordSize == 28 && !section.IdBytes && !section.RelationBytes && !table.CopyCount,
        "unverified SkillLine record layout");
    for (std::uint32_t index = 0; index < section.RecordCount; ++index)
    {
        auto row = SectionRecord(data, table, section, index);
        auto scalar = [&](std::size_t field)
        {
            return ReadScalar32(data, row.Record, table, field, row.SourceId);
        };
        Require(row.SourceId && scalar(5) == row.SourceId, "SkillLine inline ID differs");
        out << "skillLineID=" << row.SourceId << " parent=" << scalar(9)
            << " spellBook=" << std::bit_cast<std::int32_t>(scalar(12)) << '\n';
    }
}

void DescribeSkillLineAbility(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)ReadableCatalogIds(table, 0xFF4446F6, 0x224F7EA0, 18, 16384);
    auto const& section = SingleReadableSection(table);
    Require(table.RecordSize == 20 && !section.IdBytes && !table.CopyCount && table.PackedOffset == 8,
        "unverified SkillLineAbility record layout");
    auto parents = ReadSectionParents(data, table, section);
    auto const& race = table.Columns[17];
    Require(race.Compression == 4 && race.BitOffset == 132 && race.BitSize == 5 &&
        race.Parameters[0] == 68 && race.Parameters[1] == 5 && race.Parameters[2] == 2,
        "unverified SkillLineAbility race mask layout");
    out << "abilityRaceColumn compression=" << race.Compression << " offset=" << race.BitOffset
        << " size=" << race.BitSize << " packedOffset=" << race.Parameters[0]
        << " width=" << race.Parameters[1] << " array=" << race.Parameters[2] << '\n';
    for (std::uint32_t index = 0; index < section.RecordCount; ++index)
    {
        auto row = SectionRecord(data, table, section, index);
        auto scalar = [&](std::size_t field, std::size_t width = 4)
        {
            return ReadScalar32(data, row.Record, table, field, row.SourceId, width);
        };
        Require(row.SourceId && scalar(2) == row.SourceId && scalar(3, 2) == parents[index] &&
            parents[index] && parents[index] <= 65535, "SkillLineAbility inline identity or parent differs");
        out << "skillAbilityID=" << row.SourceId << " skill=" << parents[index]
            << " spell=" << std::bit_cast<std::int32_t>(scalar(4))
            << " classMask=" << scalar(6) << " acquire=" << std::bit_cast<std::int32_t>(scalar(8))
            << " rank=" << SignedCatalogShort(scalar(5, 2));
        auto mask = ReadPalletArray32<2>(data, row.Record, table, 17);
        out << " race0=" << mask[0] << " race1=" << mask[1] << '\n';
    }
}

std::int32_t SignedCatalogByte(std::uint32_t value);

template<class Describe>
void DescribeCatalogCopies(Bytes data, Wdc5Table const& table, Wdc5Section const& section,
    std::ostringstream& out, char const* label, Describe describe)
{
    std::unordered_map<std::uint32_t, std::string> values;
    values.reserve(table.RecordIds.size());
    for (std::uint32_t index = 0; index < section.RecordCount; ++index)
    {
        auto row = SectionRecord(data, table, section, index);
        auto [value, inserted] = values.emplace(row.SourceId, describe(row));
        Require(row.SourceId && inserted, "invalid item catalog record");
        out << label << '=' << row.SourceId << " source=" << row.SourceId << value->second << '\n';
    }

    for (auto const& [id, source] : table.RecordCopies)
    {
        auto value = values.find(source);
        Require(id && value != values.end(), "item catalog copy source unavailable");
        out << label << '=' << id << " source=" << source << value->second << '\n';
    }
}

void DescribeItem(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)ReadableCatalogIds(table, 0x50238EC2, 0x9A2A4834, 16, 65536);
    auto const& section = SingleReadableSection(table);
    Require(table.RecordSize == 9 && section.IdBytes == std::uint64_t(section.RecordCount) * 4 &&
        !section.RelationBytes, "unverified Item record layout");
    DescribeCatalogCopies(data, table, section, out, "itemID", [&](RecordView const& row)
    {
        auto scalar = [&](std::size_t field, std::size_t width = 4)
        {
            return ReadScalar32(data, row.Record, table, field, row.SourceId, width);
        };
        auto subclass = scalar(1, 1);
        Require(subclass <= 255, "Item subclass outside uint8");
        std::ostringstream fields;
        fields << " class=" << std::bit_cast<std::int32_t>(scalar(0)) << " subclass=" << subclass
            << " inventory=" << SignedCatalogByte(scalar(3, 1))
            << " icon=" << std::bit_cast<std::int32_t>(scalar(7));
        return fields.str();
    });
}

void DescribeItemClass(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)CompleteCatalogIds(table, 0xB977271E, 0x35680EB8, 4, 256);
    auto const& section = SingleReadableSection(table);
    Require(table.RecordSize == 8 && section.IdBytes == std::uint64_t(section.RecordCount) * 4 &&
        !section.RelationBytes && !table.CopyCount, "unverified ItemClass record layout");
    for (std::uint32_t index = 0; index < section.RecordCount; ++index)
    {
        auto row = SectionRecord(data, table, section, index);
        auto cls = SignedCatalogByte(ReadScalar32(data, row.Record, table, 1, row.SourceId, 1));
        Require(row.SourceId, "invalid ItemClass record ID");
        out << "itemClassID=" << row.SourceId << " class=" << cls << '\n';
    }
}

void DescribeItemEffect(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)ReadableCatalogIds(table, 0x4002A5B1, 0x4CA77678, 9, 32768);
    auto const& section = SingleReadableSection(table);
    Require(table.RecordSize == 7 && section.IdBytes == std::uint64_t(section.RecordCount) * 4 &&
        !section.RelationBytes, "unverified ItemEffect record layout");
    DescribeCatalogCopies(data, table, section, out, "itemEffectID", [&](RecordView const& row)
    {
        auto scalar = [&](std::size_t field, std::size_t width = 4)
        {
            return ReadScalar32(data, row.Record, table, field, row.SourceId, width);
        };
        // Keep the exact narrow-field storage values. ItemEffect category has observed values beyond uint16.
        std::ostringstream fields;
        fields << " slotRaw=" << scalar(0, 1) << " triggerRaw=" << scalar(1, 1)
            << " chargesRaw=" << scalar(2, 2)
            << " cooldown=" << std::bit_cast<std::int32_t>(scalar(3))
            << " categoryCooldown=" << std::bit_cast<std::int32_t>(scalar(4)) << " categoryRaw=" << scalar(5, 2)
            << " spell=" << std::bit_cast<std::int32_t>(scalar(6)) << " specRaw=" << scalar(7, 2)
            << " condition=" << std::bit_cast<std::int32_t>(scalar(8));
        return fields.str();
    });
}

void DescribeItemEffectLinks(Bytes data, Wdc5Table const& table, std::ostringstream& out)
{
    (void)ReadableCatalogIds(table, 0x00CB674F, 0x96F083AD, 1, 32768);
    auto const& section = SingleReadableSection(table);
    Require(table.RecordSize == 3 && section.IdBytes == std::uint64_t(section.RecordCount) * 4 &&
        !table.CopyCount, "unverified ItemXItemEffect record layout");
    auto parents = ReadSectionParents(data, table, section);
    for (std::uint32_t index = 0; index < section.RecordCount; ++index)
    {
        auto row = SectionRecord(data, table, section, index);
        auto effect = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 0, row.SourceId));
        Require(row.SourceId && parents[index], "invalid ItemXItemEffect record identity");
        out << "itemEffectLinkID=" << row.SourceId << " item=" << parents[index] << " effect=" << effect << '\n';
    }
}

std::string NameHex(std::string const& name)
{
    Require(name.size() <= 512, "catalog name outside bound");
    if (name.empty())
        return "-";

    constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(name.size() * 2);
    for (unsigned char c : name)
    {
        hex += digits[c >> 4];
        hex += digits[c & 15];
    }
    return hex;
}

std::int32_t SignedCatalogByte(std::uint32_t value)
{
    Require(value <= 255 || value >= 0xFFFFFF80U, "catalog signed byte outside range");
    return std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(value));
}
}

std::string DescribeCatalog(Bytes data, Wdc5Table const& table, std::uint32_t fileDataId)
{
    std::ostringstream out;
    if (fileDataId == 1353545)
    {
        Require(table.LayoutHash == 0x9995B797 && table.FieldCount == 24, "unverified AreaTable layout");
        RecordView record = FindRecord(data, table, 9);
        out << "areaId=9 name=" << ReadString(data, table, record, 1, 9)
            << " continentId=" << ReadScalar32(data, record.Record, table, 2, 9, 2)
            << " parentAreaId=" << ReadScalar32(data, record.Record, table, 3, 9, 2);
    }
    else if (fileDataId == 1305311)
    {
        Require(table.LayoutHash == 0x4F44C796 && table.FieldCount == 51, "unverified ChrRaces layout");
        RecordView record = FindRecord(data, table, 1);
        out << "raceId=1 clientFile=" << ReadString(data, table, record, 1, 1) << "\nraceIDs=";
        auto rows = ReadRaceCreation(data, table);
        for (auto const& row : rows)
            out << row.Id << ' ';
        out << '\n';
        for (auto const& row : rows)
            out << "raceCreationID=" << row.Id << " flags=" << row.Flags << " faction=" << row.FactionId
                << " start=" << row.StartingLevel << " raceBit=" << row.PlayableRaceBit << '\n';
    }
    else if (fileDataId == 1361031)
    {
        Require(table.LayoutHash == 0xAFC9B0C2 && table.FieldCount == 43, "unverified ChrClasses layout");
        RecordView record = FindRecord(data, table, 1);
        out << "classId=1 clientFile=" << ReadString(data, table, record, 1, 1) << "\nclassIDs=";
        auto rows = ReadClassCreation(data, table);
        for (auto const& row : rows)
            out << row.Id << ' ';
        out << '\n';
        for (auto const& row : rows)
            out << "classCreationID=" << row.Id << " flags=" << row.Flags << " start=" << row.StartingLevel << '\n';
    }
    else if (fileDataId == 1343386)
    {
        for (auto const& row : ReadCharBaseInfo(data, table))
            out << "charBaseID=" << row.Id << " race=" << unsigned(row.Race) << " class=" << unsigned(row.Class)
                << " otherFactionRace=" << int(row.OtherFactionRace) << '\n';
    }
    else if (fileDataId == 1990283)
        DescribeSpellName(data, table, out);
    else if (fileDataId == 1140088)
        DescribeSpellEffect(data, table, out);
    else if (fileDataId == 1240935)
        DescribeSkillLine(data, table, out);
    else if (fileDataId == 1266278)
        DescribeSkillLineAbility(data, table, out);
    else if (fileDataId == 841626)
        DescribeItem(data, table, out);
    else if (fileDataId == 1140189)
        DescribeItemClass(data, table, out);
    else if (fileDataId == 969941)
        DescribeItemEffect(data, table, out);
    else if (fileDataId == 3177687)
        DescribeItemEffectLinks(data, table, out);
    else if (fileDataId == 841620)
    {
        auto ids = CompleteCatalogIds(table, 0x13C403A5, 0x44BD453C, 14, 2048);
        auto owners = ReadGameObjectOwners(data, table);
        Require(table.RecordSize == 44 && table.PackedOffset == 32, "unexpected GameObjects record size");
        constexpr std::array<std::uint32_t, 14> compression{0, 0, 0, 5, 5, 5, 3, 3, 3, 2, 2, 2, 2, 4};
        for (std::size_t i = 0; i < compression.size(); ++i)
            Require(table.Columns[i].Compression == compression[i], "unverified GameObjects column compression");

        for (std::size_t i = 3; i < 6; ++i)
        {
            constexpr std::array<std::uint32_t, 3> offsets{0, 21, 34};
            constexpr std::array<std::uint32_t, 3> widths{21, 13, 18};
            auto const& c = table.Columns[i];
            Require(c.Parameters[0] == offsets[i - 3] && c.Parameters[1] == widths[i - 3],
                "unverified GameObjects inline field width");
        }
        for (auto id : ids)
        {
            auto row = FindRecord(data, table, id);
            auto scalar = [&](std::size_t field)
            {
                return ReadScalar32(data, row.Record, table, field, row.SourceId);
            };
            auto position = ReadDirectFloatArray<3>(row.Record, table.Columns[1]);
            auto rotation = ReadDirectFloatArray<4>(row.Record, table.Columns[2]);
            auto owner = scalar(4);
            auto display = scalar(5);
            auto scale = scalar(7);
            Require(scalar(3) == id && owner == owners.at(row.Index) && display <= 0x7FFFFFFF &&
                std::isfinite(std::bit_cast<float>(scale)), "GameObjects inline identity or value differs");
            out << "gameObjectID=" << id << " owner=" << owner << " display=" << display
                << " nameHex=" << NameHex(ReadString(data, table, row, 0, row.SourceId, true))
                << " posBits=" << position[0] << ',' << position[1] << ',' << position[2]
                << " rotBits=" << rotation[0] << ',' << rotation[1] << ',' << rotation[2] << ',' << rotation[3]
                << " flags=" << scalar(6) << " scaleBits=" << scale << " type=" << scalar(8)
                << " phaseUse=" << scalar(9) << " phase=" << scalar(10) << " phaseGroup=" << scalar(11) << '\n';
        }
    }
    else if (fileDataId == 841631)
    {
        for (auto id : ReadableCatalogIds(table, 0xC9D6B6B3, 0x6E14C900, 11, 512))
        {
            auto row = FindRecord(data, table, id);
            auto displays = ReadPalletArray32<4>(data, row.Record, table, 8);
            out << "creatureID=" << id << " source=" << row.SourceId
                << " nameHex=" << NameHex(ReadString(data, table, row, 0, row.SourceId, true));
            for (std::size_t i = 0; i < displays.size(); ++i)
            {
                Require(displays[i] <= 0x7FFFFFFF, "negative creature display ID");
                out << " display" << i << '=' << displays[i];
            }
            out << '\n';
        }
    }
    else if (fileDataId == 1108759)
    {
        for (auto id : ReadableCatalogIds(table, 0xBFDAF9F1, 0x7275F5F6, 28, 20000))
        {
            auto row = FindRecord(data, table, id);
            auto model = ReadScalar32(data, row.Record, table, 1, row.SourceId, 2);
            Require(model <= 65535, "creature display model outside unsigned short");
            out << "creatureDisplayID=" << id << " source=" << row.SourceId << " model=" << model << '\n';
        }
    }
    else if (fileDataId == 1365368)
    {
        for (auto id : CompleteCatalogIds(table, 0x7F695FA5, 0x0F5449F8, 34, 2048))
        {
            auto row = FindRecord(data, table, id);
            out << "creatureModelID=" << id << " source=" << row.SourceId
                << " file=" << ReadScalar32(data, row.Record, table, 2, row.SourceId) << '\n';
        }
    }
    else if (fileDataId == 1266277)
    {
        for (auto id : ReadableCatalogIds(table, 0x6D100DCB, 0x16D1DD61, 9, 4096))
        {
            auto row = FindRecord(data, table, id);
            auto read = [&](std::size_t field)
            {
                return std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, field, row.SourceId));
            };
            out << "gameObjectDisplayID=" << id << " source=" << row.SourceId << " file=" << read(1)
                << " alternate=" << read(5) << " creature=" << read(6) << " item=" << read(7) << '\n';
        }
    }
    else if (fileDataId == 3490304)
    {
        for (auto id : CompleteCatalogIds(table, 0xA7E150FE, 0xA203BC29, 4))
        {
            auto row = FindRecord(data, table, id);
            auto race = SignedCatalogByte(ReadScalar32(data, row.Record, table, 0, row.SourceId, 1));
            auto model = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 1, row.SourceId));
            auto sex = SignedCatalogByte(ReadScalar32(data, row.Record, table, 2, row.SourceId, 1));
            auto slots = ReadScalar32(data, row.Record, table, 3, row.SourceId);
            out << "raceModelID=" << id << " race=" << race << " model=" << model << " sex=" << sex
                << " slots=" << slots << '\n';
        }
    }
    else if (fileDataId == 3384313)
    {
        for (auto id : CompleteCatalogIds(table, 0x49349C6E, 0x03FAB755, 17))
        {
            auto row = FindRecord(data, table, id);
            auto sex = SignedCatalogByte(ReadScalar32(data, row.Record, table, 3, row.SourceId, 1));
            auto display = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 4, row.SourceId));
            auto flags = ReadScalar32(data, row.Record, table, 6, row.SourceId);
            out << "modelID=" << id << " sex=" << sex << " display=" << display << " flags=" << flags << '\n';
        }
    }
    else if (fileDataId == 3384247)
    {
        for (auto id : CompleteCatalogIds(table, 0x2FB7905B, 0xDCC2A86E, 13))
        {
            auto row = FindRecord(data, table, id);
            auto flags = ReadScalar32(data, row.Record, table, 3, row.SourceId);
            auto model = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 4, row.SourceId));
            auto req = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 10, row.SourceId));
            out << "appearanceOptionID=" << id << " model=" << model << " flags=" << flags
                << " requirement=" << req << '\n';
        }
    }
    else if (fileDataId == 3450554)
    {
        for (auto id : CompleteCatalogIds(table, 0x681D0F3D, 0x9559C358, 11, 16384))
        {
            auto row = FindRecord(data, table, id);
            auto option = ReadScalar32(data, row.Record, table, 2, row.SourceId);
            auto req = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 3, row.SourceId));
            auto vis = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 4, row.SourceId));
            out << "appearanceChoiceID=" << id << " option=" << option << " requirement=" << req
                << " visibility=" << vis << '\n';
        }
    }
    else if (fileDataId == 3450453)
    {
        for (auto id : CompleteCatalogIds(table, 0x61431A65, 0xCA154412, 9))
        {
            auto row = FindRecord(data, table, id);
            auto read = [&](std::size_t field) { return ReadScalar32(data, row.Record, table, field, row.SourceId); };
            auto mask = ReadPalletArray32<2>(data, row.Record, table, 8);
            out << "appearanceReqID=" << id << " flags=" << read(1) << " classMask=" << read(2)
                << " regionMask=" << read(3) << " achievement=" << std::bit_cast<std::int32_t>(read(4))
                << " quest=" << std::bit_cast<std::int32_t>(read(5)) << " archive=" << std::bit_cast<std::int32_t>(read(6))
                << " item=" << std::bit_cast<std::int32_t>(read(7)) << " raceMaskLow=" << mask[0]
                << " raceMaskHigh=" << mask[1] << '\n';
        }
    }
    else if (fileDataId == 4724136)
    {
        for (auto id : CompleteCatalogIds(table, 0x792F71F4, 0x52C27B83, 2))
            out << "appearanceVisReqID=" << id << '\n';
    }
    else if (fileDataId == 1344281)
    {
        Require(table.TableHash == 0xE00A47FB && table.LayoutHash == 0x713CE8BB && table.FieldCount == 5 &&
            table.Columns.size() == 5 && table.RecordCount == table.RecordIds.size() + table.UnavailableRecords &&
            table.RecordCopies.empty() && table.CopyCount == 0 && table.RecordIds.size() <= 2048,
            "unverified partial CharacterLoadout catalog");
        auto ids = table.RecordIds;
        std::sort(ids.begin(), ids.end());
        for (auto id : ids)
        {
            auto row = FindRecord(data, table, id);
            auto cls = SignedCatalogByte(ReadScalar32(data, row.Record, table, 0, row.SourceId, 1));
            auto purpose = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 1, row.SourceId));
            auto context = ReadScalar32(data, row.Record, table, 2, row.SourceId, 1);
            Require(context <= 255, "loadout context outside unsigned byte");
            auto unknown = std::bit_cast<std::int32_t>(ReadScalar32(data, row.Record, table, 3, row.SourceId));
            auto mask = ReadPalletArray32<2>(data, row.Record, table, 4);
            out << "loadoutID=" << id << " class=" << cls << " purpose=" << purpose << " context=" << context
                << " unknown=" << unknown << " raceMaskLow=" << mask[0] << " raceMaskHigh=" << mask[1] << '\n';
        }
    }
    else if (fileDataId == 1302846)
    {
        for (auto id : CompleteCatalogIds(table, 0x65C39BA7, 0x0C7A1862, 2))
        {
            auto row = FindRecord(data, table, id);
            auto loadout = ReadScalar32(data, row.Record, table, 0, row.SourceId, 2);
            Require(loadout <= 65535, "loadout item parent outside unsigned short");
            auto item = ReadScalar32(data, row.Record, table, 1, row.SourceId);
            out << "loadoutItemID=" << id << " loadout=" << loadout << " item=" << item << '\n';
        }
    }
    else if (fileDataId == 1371380)
    {
        Require(table.LayoutHash == 0xD1ECEEC9 && table.FieldCount == 21, "unverified LiquidType layout");
        RecordView record = FindRecord(data, table, 1);
        out << "liquidTypeId=1 name=" << ReadString(data, table, record, 0, 1)
            << " soundBank=" << ReadScalar32(data, record.Record, table, 3, 1, 1)
            << " materialId=" << ReadScalar32(data, record.Record, table, 14, 1, 1);
    }
    else if (fileDataId == 1080949)
    {
        for (auto id : CompleteCatalogIds(table, 0x91F6599, 0xE7594137, 4))
        {
            auto record = FindRecord(data, table, id);
            out << "configID=" << id
                << " playerKillingAllowed=" << ReadScalar32(data, record.Record, table, 0, record.SourceId, 1)
                << " roleplaying=" << ReadScalar32(data, record.Record, table, 1, record.SourceId, 1) << '\n';
        }
    }
    else if (fileDataId == 1068162)
    {
        out << "categoryIDs=";
        for (auto id : CompleteCatalogIds(table, 0xC7ED797D, 0x8710BE94, 6))
            out << id << ' ';
    }
    else if (fileDataId == 1082876)
    {
        std::vector<std::uint32_t> values;
        for (auto id : CompleteCatalogIds(table, 0xA77E7F0D, 0x66694D4D, 7))
        {
            auto record = FindRecord(data, table, id);
            values.push_back(ReadScalar32(data, record.Record, table, 2, record.SourceId, 2));
        }
        std::sort(values.begin(), values.end());
        values.erase(std::unique(values.begin(), values.end()), values.end());
        out << "regionFieldValues=";
        for (auto id : values)
            out << id << ' ';
    }
    else if (fileDataId == 7929271)
    {
        for (auto const& row : ReadSuperDistricts(data, table))
            out << "superDistrictID=" << row.Id << " contentSetID=" << row.ContentSetId
                << " unknown=" << row.Unknown << '\n';
    }
    else if (fileDataId == 1132538)
    {
        Require(table.LayoutHash == 0x98E5D7AA && table.FieldCount == 2, "unverified LiquidMaterial layout");
        out << "materialIds=";
        for (std::uint32_t id : table.RecordIds)
            out << id << ' ';

        for (auto const& [id, source] : table.RecordCopies)
            out << id << "(copy:" << source << ") ";
    }

    return out.str();
}

Wdc5LiquidType ReadLiquidType(Bytes data, Wdc5Table const& table, std::uint32_t id)
{
    Require(table.LayoutHash == 0xD1ECEEC9 && table.FieldCount == 21, "unverified LiquidType layout");
    RecordView record = FindRecord(data, table, id);
    return { ReadScalar32(data, record.Record, table, 14, record.SourceId, 1),
        ReadScalar32(data, record.Record, table, 3, record.SourceId, 1) };
}

std::uint32_t ReadLiquidMaterialFormat(Bytes data, Wdc5Table const& table, std::uint32_t id)
{
    Require(table.LayoutHash == 0x98E5D7AA && table.FieldCount == 2, "unverified LiquidMaterial layout");
    RecordView record = FindRecord(data, table, id);
    std::uint32_t format = ReadScalar32(data, record.Record, table, 1, record.SourceId, 1) & 0xFF;
    Require(format <= 5, "unsupported LiquidMaterial vertex format");
    return format;
}

std::uint32_t ReadLiquidMaterialFlags(Bytes data, Wdc5Table const& table, std::uint32_t id)
{
    Require(table.LayoutHash == 0x98E5D7AA && table.FieldCount == 2, "unverified LiquidMaterial layout");
    RecordView record = FindRecord(data, table, id);
    return ReadScalar32(data, record.Record, table, 0, record.SourceId, 1);
}
