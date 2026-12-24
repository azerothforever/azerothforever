/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_CLIENT_BUILD_H
#define AZEROTHFOREVER_CLIENT_BUILD_H

#include <cstdint>
#include <string_view>

namespace Forever::Bnet
{
// Install product is distinct from the BNet program. Only the local target profile is known.
inline constexpr std::string_view TargetProduct = "wowf";
inline constexpr std::uint32_t TargetBuild = 71619;
inline constexpr std::string_view TargetProgram = "WoW";
inline constexpr std::string_view TargetPlatform = "Wn64";
inline constexpr std::string_view TargetLocale = "zhCN";

enum class BuildIdentityStatus
{
    TargetIdentity,
    UnsupportedBuild,
    UnsupportedProgram,
    UnsupportedPlatform,
    UnsupportedLocale
};

// This is a build/identity eligibility check, not password, ticket or account authentication.
constexpr BuildIdentityStatus ValidateTargetIdentity(std::uint32_t applicationVersion, std::string_view program,
    std::string_view platform, std::string_view locale) noexcept
{
    if (applicationVersion != TargetBuild)
        return BuildIdentityStatus::UnsupportedBuild;
    if (program != TargetProgram)
        return BuildIdentityStatus::UnsupportedProgram;
    if (platform != TargetPlatform)
        return BuildIdentityStatus::UnsupportedPlatform;
    if (locale != TargetLocale)
        return BuildIdentityStatus::UnsupportedLocale;
    return BuildIdentityStatus::TargetIdentity;
}
}

#endif
