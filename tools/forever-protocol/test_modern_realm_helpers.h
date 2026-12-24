/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_TEST_MODERN_REALM_HELPERS_H
#define AZEROTHFOREVER_TEST_MODERN_REALM_HELPERS_H

#include "ModernGameUtilities.h"
#include "bnet_game_utilities_v2.pb.h"
#include <boost/json.hpp>
#include <zlib.h>
#include <stdexcept>

namespace TestRealm
{
namespace json = boost::json;
namespace wire = ::forever::bnet::wire;
constexpr std::uint32_t Address = (70u << 24) | (1u << 16) | 70u;
constexpr std::string_view SubRegion = "70-1-70";

inline void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

inline std::shared_ptr<Forever::Bnet::ModernRealmCatalog const> Catalog()
{
    using namespace Forever::Bnet;
    return std::make_shared<ModernRealmCatalog const>(std::vector<ModernRealmInfo>{
        {2, Address, 71619, "Offline Synthetic Realm", 1, 1, 1, 1, 137, 2},
        {3, Address + 1, 71619, "Other Synthetic Realm", 1, 1, 1, 1, 136, 1}
    });
}

inline wire::UtilityProcessTaskRequest Command(std::string_view name, std::string_view value = {})
{
    wire::UtilityProcessTaskRequest request;
    auto* attr = request.add_attribute();
    attr->set_name(name.data(), name.size());
    attr->mutable_value()->set_string_value(std::string(value));
    return request;
}

inline void Blob(wire::UtilityProcessTaskRequest& request, std::string_view name, std::string const& value)
{
    auto* attr = request.add_attribute();
    attr->set_name(name.data(), name.size());
    attr->mutable_value()->set_blob_value(value);
}

inline wire::UtilityProcessTaskRequest Ticket(std::uint64_t account, std::uint32_t region,
    std::uint32_t build = 71619, std::uint32_t arch = 0x783634, std::uint32_t secretLength = 32)
{
    auto request = Command("Command_RealmListTicketRequest_v1_test");
    Blob(request, "Param_Identity", "JSONRealmListTicketIdentity:" +
        json::serialize(json::object{{"gameAccountID", account}, {"gameAccountRegion", region}}));
    json::array secret;
    for (std::uint32_t i = 0; i < secretLength; ++i)
        secret.emplace_back(i % 256);
    json::object info{
        {"platform", 0x576E3634}, {"buildVariant", "SyntheticRelease"},
        {"type", 0x576F57}, {"timeZone", "UTC"}, {"currentTime", 1234},
        {"textLocale", 0x7A68434E}, {"audioLocale", 0x7A68434E},
        {"versionDataBuild", build}, {"version", json::object{{"versionMajor", 1}, {"versionMinor", 60},
            {"versionRevision", 1}, {"versionBuild", build}}},
        {"secret", std::move(secret)}, {"clientArch", arch}, {"systemVersion", "Synthetic Windows"},
        {"platformType", 0x57696E}, {"systemArch", 0x783634}
    };
    Blob(request, "Param_ClientInfo", "JSONRealmListTicketClientInformation:" +
        json::serialize(json::object{{"info", std::move(info)}}));
    return request;
}

inline json::object Decode(std::string_view bytes, std::string_view prefix)
{
    Check(bytes.size() > 4, "compressed realm blob too short");
    std::uint32_t length = 0;
    for (std::size_t i = 0; i < 4; ++i)
        length |= std::uint32_t(static_cast<unsigned char>(bytes[i])) << (8 * i);
    Check(length > prefix.size() && length <= 256 * 1024, "realm decompressed length invalid");
    std::string text(length, ' ');
    uLongf actual = length;
    Check(uncompress(reinterpret_cast<Bytef*>(text.data()), &actual,
        reinterpret_cast<Bytef const*>(bytes.data() + 4), static_cast<uLong>(bytes.size() - 4)) == Z_OK &&
        actual == length && text.back() == '\0' && text.starts_with(prefix), "realm compressed envelope invalid");
    return json::parse(std::string_view(text).substr(prefix.size(), length - prefix.size() - 1)).as_object();
}
}

#endif
