/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Protocol reference: TrinityCore / Karrz1/ForeverCore@719197e GameUtilities v2.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_GAME_UTILITIES_H
#define AZEROTHFOREVER_MODERN_GAME_UTILITIES_H

#include "ModernRealmCatalog.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace Forever::Bnet
{
inline constexpr std::uint32_t GameUtilitiesV2Hash = 0x5DBB51C2;
struct AuthorizedGameAccount
{
    std::uint64_t Id;
    std::uint32_t Region;
};

struct GameUtilityReply
{
    std::uint32_t Status;
    std::string Payload;
};

// One per authenticated connection. Caller must supply current authorized accounts at every call.
// The reference RealmListTicket marker is never a transferable credential.
class ModernGameUtilities
{
public:
    explicit ModernGameUtilities(std::shared_ptr<ModernRealmCatalog const> catalog = {});
    GameUtilityReply Handle(std::uint32_t method, std::span<std::uint8_t const> payload,
        std::span<AuthorizedGameAccount const> accounts);

private:
    std::shared_ptr<ModernRealmCatalog const> _catalog;
    std::optional<AuthorizedGameAccount> _selected;
};
}

#endif
