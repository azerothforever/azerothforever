/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_SERVER_OPTIONS_H
#define AZEROTHFOREVER_MODERN_SERVER_OPTIONS_H

#include "ModernAuthRepository.h"
#include <span>
#include <string>
#include <string_view>

namespace Forever::Bnet
{
struct ModernServerOptions
{
    enum class Action { Serve, Help, Version };
    Action Mode = Action::Serve;
    unsigned BnetPort = 0;
    unsigned HttpsPort = 0;
    std::string Origin;
    std::string Certificate;
    std::string PrivateKey;
    ModernDbOptions Database;
};

// Does not read files, open listeners, or read credentials.
ModernServerOptions ParseModernServerOptions(std::span<std::string_view const> args);
}

#endif
