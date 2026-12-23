/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * AzerothForever local CASC probe.
 */

#include <CascLib.h>
#include <array>
#include <charconv>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string_view>
#include <system_error>

namespace
{
constexpr DWORD TargetBuild = 71619;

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

    std::array<char, 4> magic{};
    DWORD bytesRead = 0;
    if (!CascReadFile(file.get(), magic.data(), static_cast<DWORD>(magic.size()), &bytesRead) ||
        bytesRead != magic.size())
        return Fail("Unable to read complete DB2 header magic");

    if (magic[0] != 'W' || magic[1] != 'D' || magic[2] != 'C' || magic[3] < '1' || magic[3] > '9')
    {
        std::cerr << "File is not a modern WDC-format DB2 table.\n";
        return 1;
    }

    std::cout << "build=" << product.BuildNumber << " fileDataId=" << fileDataId << " bytes=" << size
        << " format=" << std::string_view(magic.data(), magic.size()) << '\n';
    return 0;
}
