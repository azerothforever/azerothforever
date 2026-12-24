/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Protocol reference: TrinityCore / Karrz1/ForeverCore@719197e RealmList and RealmHandle.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_REALM_CATALOG_H
#define AZEROTHFOREVER_MODERN_REALM_CATALOG_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Forever::Bnet
{
struct ModernRealmInfo
{
    std::uint32_t GameRegion; // explicit account-region permission, distinct from packed realm region
    std::uint32_t Address;    // region:8 | site:8 | realm id:16
    std::uint32_t Build;
    std::string Name;
    std::uint32_t ConfigTimezone;
    std::uint32_t ConfigCategory;
    std::uint32_t ConfigRules;
    std::uint32_t ConfigLanguage;
    std::uint32_t ContentSet;
    std::uint32_t SuperDistrict;
};

// The catalog contains only explicitly supplied metadata. World login is not yet verified;
// every listed realm is offline, and this interface cannot issue a join grant.
class ModernRealmCatalog
{
public:
    explicit ModernRealmCatalog(std::vector<ModernRealmInfo> realms = {});
    std::vector<std::string> SubRegions(std::uint32_t gameRegion) const;
    std::string RealmList(std::uint32_t gameRegion, std::string_view subRegion) const;
    std::string SuperDistrictList(std::uint32_t gameRegion) const;
    static std::string EmptyCharacterCounts();
    static std::string EmptyBleepProxies();

private:
    std::vector<ModernRealmInfo> _realms;
};

// Exact reference subregion shape. Validated catalog entries must have all three components.
std::string ModernSubRegion(std::uint32_t address);
}

#endif
