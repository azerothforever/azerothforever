/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Wdc5.h"
#include <cstdint>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using Bytes = std::vector<std::uint8_t>;

void Put(Bytes& bytes, std::size_t offset, std::uint32_t number)
{
    for (std::size_t i = 0; i < 4; ++i)
        bytes.at(offset + i) = static_cast<std::uint8_t>(number >> (8 * i));
}

Bytes Fixture()
{
    Bytes data(280, 0);
    Put(data, 0, 0x35434457);
    Put(data, 4, 5);
    Put(data, 136, 1);
    Put(data, 140, 1);
    Put(data, 144, 4);
    Put(data, 152, 12);
    Put(data, 156, 42);
    Put(data, 160, 7);
    Put(data, 164, 7);
    Put(data, 172, 0xFFFF0000);
    Put(data, 176, 1);
    Put(data, 188, 24);
    Put(data, 200, 1);
    Put(data, 212, 272);
    Put(data, 216, 1);
    Put(data, 228, 4);
    Put(data, 248, 32U << 16);
    Put(data, 272, 123);
    Put(data, 276, 7);
    return data;
}

void ExpectRejected(std::function<void(Bytes&)> const& mutate)
{
    Bytes data = Fixture();
    mutate(data);
    try
    {
        ReadWdc5(data);
    }
    catch (std::runtime_error const&)
    {
        return;
    }

    throw std::runtime_error("malformed fixture was not rejected");
}
}

int main()
{
    try
    {
        Bytes data = Fixture();
        Wdc5Table table = ReadWdc5(data);
        if (table.RecordCount != 1 || table.RecordSize != 4 || table.LayoutHash != 42 ||
            table.RecordIds != std::vector<std::uint32_t>{7} || table.MinId != 7 || table.MaxId != 7 ||
            table.Columns.size() != 1 || table.Sections.size() != 1)
            throw std::runtime_error("valid fixture produced incorrect metadata");

        ExpectRejected([](Bytes& bytes) { Put(bytes, 0, 0); });
        ExpectRejected([](Bytes& bytes) { bytes.resize(203); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 212, 1000); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 228, 8); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 256, 6); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 136, 2); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 276, 8); });
        ExpectRejected([](Bytes& bytes) { bytes.pop_back(); });
        ExpectRejected([](Bytes& bytes) { Put(bytes, 172, 0xFFFF0001); });

        // One readable and one encrypted trailing section.
        // Unavailable records must never be zero-filled.
        Bytes partial = Fixture();
        partial.insert(partial.begin() + 244, 40, 0);
        Put(partial, 136, 2);
        Put(partial, 164, 8);
        Put(partial, 200, 2);
        Put(partial, 212, 312);
        Put(partial, 244, 1);
        Put(partial, 252, 320);
        Put(partial, 256, 1);
        Put(partial, 268, 4);
        Wdc5Table prefix = ReadWdc5Prefix(partial, 328);
        if (prefix.RecordCount != 2 || prefix.RecordIds.size() != 1 || prefix.UnavailableRecords != 1 ||
            prefix.EncryptedSections != 1)
            throw std::runtime_error("partial WDC5 record accounting failed");

        std::cout << "WDC5 fixture, 9 rejection cases and encrypted-tail accounting passed\n";
        return 0;
    }
    catch (std::exception const& err)
    {
        std::cerr << err.what() << '\n';
        return 1;
    }
}
