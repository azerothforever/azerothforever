/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * AzerothForever local CASC probe.
 */

#include "Wdc5.h"
#include <CascLib.h>
#include <array>
#include <charconv>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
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

int Fail(char const* message)
{
    std::cerr << message << " (CascLib error " << GetCascError() << ")\n";
    return 1;
}
}

int main(int argc, char** argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: forever_casc_probe <client root> <DB2 FileDataID>\n";
        return 2;
    }

    std::string_view idText(argv[2]);
    std::uint32_t fileDataId = 0;
    auto [end, error] = std::from_chars(idText.data(), idText.data() + idText.size(), fileDataId);
    if (error != std::errc{} || end != idText.data() + idText.size() || fileDataId == 0)
    {
        std::cerr << "FileDataID must be a positive uint32.\n";
        return 2;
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
        if (fileDataId == 1349477)
        {
            for (std::uint32_t mapId : {0U, 1U})
            {
                Wdc5MapReference entry = ReadMapReference(data, table, mapId);
                std::cout << "mapId=" << entry.MapId << " directory=" << entry.Directory
                    << " wdtFileDataId=" << entry.WdtFileDataId << '\n';
            }
        }
    }
    catch (std::runtime_error const& error)
    {
        std::cerr << "WDC5 validation failed: " << error.what() << '\n';
        return 1;
    }

    return partial ? 3 : 0;
}
