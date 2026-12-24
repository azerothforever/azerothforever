/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Protocol reference: TrinityCore / Karrz1/ForeverCore@719197e RealmList and RealmHandle.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernRealmCatalog.h"
#include "ForeverClientBuild.h"
#include <boost/json.hpp>
#include <zlib.h>
#include <algorithm>
#include <array>
#include <set>
#include <stdexcept>

namespace Forever::Bnet
{
namespace
{
namespace json = boost::json;
constexpr std::size_t MaxJsonBytes = 256 * 1024;

std::string Compress(std::string_view tag, json::object const& object)
{
    std::string text(tag);
    text += json::serialize(object);
    if (text.size() >= MaxJsonBytes)
        throw std::length_error("Realm response exceeds local bound");
    text.push_back('\0');
    auto length = static_cast<uLong>(text.size());
    uLongf size = compressBound(length);
    std::string result(4 + size, '\0');
    for (std::size_t i = 0; i < 4; ++i)
        result[i] = static_cast<char>((length >> (i * 8)) & 0xFF);
    if (compress(reinterpret_cast<Bytef*>(result.data() + 4), &size,
        reinterpret_cast<Bytef const*>(text.data()), length) != Z_OK)
        throw std::runtime_error("Realm response compression failed");
    result.resize(4 + size);
    return result;
}

bool ValidTargetIds(ModernRealmInfo const& realm)
{
    // Actual local 71619 numeric data, not the reference's older 71542 fallback.
    constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 8> districts{{
        {1,136}, {2,137}, {3,138}, {4,140}, {5,13}, {7,156}, {14,136}, {15,139}
    }};
    auto category = realm.ConfigCategory;
    bool knownCategory = (category >= 1 && category <= 52) || category == 55 || category == 56 || category == 58 ||
        (category >= 159 && category <= 175) || (category >= 179 && category <= 199) ||
        (category >= 201 && category <= 207);
    return realm.ConfigRules >= 1 && realm.ConfigRules <= 14 && knownCategory &&
        std::find(districts.begin(), districts.end(), std::pair{realm.SuperDistrict, realm.ContentSet}) != districts.end();
}

json::object Entry(ModernRealmInfo const& realm)
{
    return {{"wowRealmAddress", realm.Address}, {"cfgTimezonesID", realm.ConfigTimezone},
        {"populationState", 0}, {"cfgCategoriesID", realm.ConfigCategory},
        {"version", json::object{{"versionMajor", 1}, {"versionMinor", 60}, {"versionRevision", 1},
            {"versionBuild", TargetBuild}}}, {"cfgRealmsID", realm.Address & 0xFFFF},
        {"flags", 0}, {"name", realm.Name}, {"cfgConfigsID", realm.ConfigRules},
        {"cfgLanguagesID", realm.ConfigLanguage}, {"cfgContentSetID", realm.ContentSet},
        {"superDistrictID", realm.SuperDistrict}, {"useBleepChance", 0.0}};
}
}

std::string ModernSubRegion(std::uint32_t address)
{
    return std::to_string(address >> 24) + "-" + std::to_string((address >> 16) & 0xFF) +
        "-" + std::to_string(address & 0xFFFF);
}

ModernRealmCatalog::ModernRealmCatalog(std::vector<ModernRealmInfo> realms) : _realms(std::move(realms))
{
    if (_realms.size() > 128)
        throw std::invalid_argument("Realm catalog exceeds local bound");
    std::set<std::uint32_t> addresses;
    for (auto const& realm : _realms)
    {
        if (!realm.GameRegion || realm.GameRegion > 255 || !(realm.Address >> 24) ||
            !((realm.Address >> 16) & 0xFF) || !(realm.Address & 0xFFFF) ||
            realm.Build != TargetBuild || !addresses.insert(realm.Address).second ||
            realm.Name.empty() || realm.Name.size() > 128 ||
            std::any_of(realm.Name.begin(), realm.Name.end(), [](unsigned char c) { return c < 32 || c == 127; }) ||
            !realm.ConfigTimezone || !realm.ConfigCategory || !realm.ConfigRules || !realm.ConfigLanguage ||
            !ValidTargetIds(realm))
            throw std::invalid_argument("Invalid explicit realm metadata");
        boost::system::error_code error;
        (void)json::parse(json::serialize(json::value(realm.Name)), error);
        if (error)
            throw std::invalid_argument("Invalid realm name encoding");
    }
    std::sort(_realms.begin(), _realms.end(), [](auto const& a, auto const& b) { return a.Address < b.Address; });
}

std::vector<std::string> ModernRealmCatalog::SubRegions(std::uint32_t gameRegion) const
{
    std::vector<std::string> result;
    for (auto const& realm : _realms)
        if (realm.GameRegion == gameRegion)
            result.push_back(ModernSubRegion(realm.Address));
    return result;
}

std::string ModernRealmCatalog::RealmList(std::uint32_t gameRegion, std::string_view subRegion) const
{
    json::array updates;
    for (auto const& realm : _realms)
        if (realm.GameRegion == gameRegion && ModernSubRegion(realm.Address) == subRegion)
            updates.emplace_back(json::object{{"wowRealmAddress", realm.Address},
                {"update", Entry(realm)}, {"deleting", false}});
    return Compress("JSONRealmListUpdates:", {{"updates", std::move(updates)}});
}

std::string ModernRealmCatalog::SuperDistrictList(std::uint32_t gameRegion) const
{
    std::set<std::uint32_t> ids;
    for (auto const& realm : _realms)
        if (realm.GameRegion == gameRegion)
            ids.insert(realm.SuperDistrict);
    json::array districts;
    for (auto id : ids)
        districts.emplace_back(json::object{{"superDistrictID", id}, {"disallowLogin", true}, {"holdDownUntilTime", 0}});
    return Compress("JSONSuperDistrictList:", {{"superDistricts", std::move(districts)}});
}

std::string ModernRealmCatalog::EmptyCharacterCounts()
{
    return Compress("JSONRealmCharacterCountList:", {{"counts", json::array{}}});
}

std::string ModernRealmCatalog::EmptyBleepProxies()
{
    return Compress("JSONBleepProxyList:", {{"proxies", json::array{}}});
}
}
