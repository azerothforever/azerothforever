/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ForeverClientBuild.h"
#include <iostream>
#include <limits>

using namespace Forever::Bnet;
using Status = BuildIdentityStatus;
static_assert(TargetBuild > std::numeric_limits<std::uint16_t>::max());
static_assert(TargetProduct != TargetProgram);
static_assert(ValidateTargetIdentity(71619, "WoW", "Wn64", "zhCN") == Status::TargetIdentity);
static_assert(ValidateTargetIdentity(71542, "WoW", "Wn64", "zhCN") == Status::UnsupportedBuild);
static_assert(ValidateTargetIdentity(12340, "WoW", "Wn64", "zhCN") == Status::UnsupportedBuild);
static_assert(ValidateTargetIdentity(static_cast<std::uint16_t>(TargetBuild), "WoW", "Wn64", "zhCN") ==
    Status::UnsupportedBuild);
static_assert(ValidateTargetIdentity(71619, "wowf", "Wn64", "zhCN") == Status::UnsupportedProgram);
static_assert(ValidateTargetIdentity(71619, "WoW", "Win", "zhCN") == Status::UnsupportedPlatform);
static_assert(ValidateTargetIdentity(71619, "WoW", "Mc64", "zhCN") == Status::UnsupportedPlatform);
static_assert(ValidateTargetIdentity(71619, "WoW", "Wn64", "enUS") == Status::UnsupportedLocale);
static_assert(ValidateTargetIdentity(71619, "WoW", "Wn64", "") == Status::UnsupportedLocale);

int main()
{
    std::cout << "Target build identity checks: 32-bit build, product/program, platform, locale passed\n";
    return 0;
}
