/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_WORLD_IDENTITY_H
#define AZEROTHFOREVER_WORLD_IDENTITY_H

#include "ForeverClientBuild.h"
#include <cstdint>

namespace Forever::World
{
// Pure scope values, not evidence of authentication. Only a trusted verifier may bind them to a session.
struct WorldIdentity
{
    std::uint64_t BnetAccount = 0;
    std::uint32_t GameAccount = 0;
    std::uint32_t RealmAddress = 0;
    std::uint32_t GameRegion = 0;
    std::uint32_t Build = 0;
    std::uint32_t PlatformType = 0;
    std::uint32_t ClientArch = 0;
    std::uint32_t ClientType = 0;
    bool operator==(WorldIdentity const&) const = default;
};

constexpr bool ValidWorldIdentity(WorldIdentity const& value) noexcept
{
    return value.BnetAccount && value.GameAccount && value.GameRegion && value.GameRegion <= 255 &&
        (value.RealmAddress >> 24) && ((value.RealmAddress >> 16) & 0xFF) && (value.RealmAddress & 0xFFFF) &&
        value.Build == Bnet::TargetBuild && value.PlatformType == 0x57696E && value.ClientArch == 0x783634 &&
        (value.ClientType == 0x576F57 || value.ClientType == 0x576F5743);
}

constexpr bool MatchesWorldRealm(WorldIdentity const& value, std::uint32_t region,
    std::uint32_t site, std::uint32_t realm) noexcept
{
    return region == (value.RealmAddress >> 24) && site == ((value.RealmAddress >> 16) & 0xFF) &&
        realm == (value.RealmAddress & 0xFFFF);
}
}

#endif
