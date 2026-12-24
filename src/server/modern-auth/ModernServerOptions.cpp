/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernServerOptions.h"
#include <algorithm>
#include <charconv>
#include <set>
#include <stdexcept>

namespace Forever::Bnet
{
namespace
{
[[noreturn]] void Invalid()
{
    // Do not echo argument values: a mistakenly supplied secret must not enter logs.
    throw std::invalid_argument("Invalid bnetserver configuration; see --help");
}

unsigned Port(std::string_view value)
{
    unsigned result = 0;
    auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size() || !result || result > 65535)
        Invalid();
    return result;
}

void CheckText(std::string_view value)
{
    if (value.empty() || value.size() > 2048 || value.starts_with("--") ||
        std::any_of(value.begin(), value.end(), [](unsigned char c) { return c < 32 || c == 127; }))
        Invalid();
}
}

ModernServerOptions ParseModernServerOptions(std::span<std::string_view const> args)
{
    ModernServerOptions options;
    if (args.size() == 1 && (args.front() == "--help" || args.front() == "--version"))
    {
        options.Mode = args.front() == "--help" ? ModernServerOptions::Action::Help : ModernServerOptions::Action::Version;
        return options;
    }

    std::set<std::string_view> seen;
    for (std::size_t i = 0; i < args.size(); i += 2)
    {
        auto flag = args[i];
        if (i + 1 >= args.size() || !seen.insert(flag).second)
            Invalid();
        auto value = args[i + 1];
        CheckText(value);

        if (flag == "--bnet-port") options.BnetPort = Port(value);
        else if (flag == "--https-port") options.HttpsPort = Port(value);
        else if (flag == "--https-origin") options.Origin = value;
        else if (flag == "--cert") options.Certificate = value;
        else if (flag == "--key") options.PrivateKey = value;
        else if (flag == "--db-host") options.Database.Host = value;
        else if (flag == "--db-port") options.Database.Port = Port(value);
        else if (flag == "--db-user") options.Database.User = value;
        else if (flag == "--db-name") options.Database.Database = value;
        else if (flag == "--db-ca") options.Database.CertificateAuthority = value;
        else if (flag == "--db-shared-memory") options.Database.SharedMemoryName = value;
        else Invalid();
    }

    if (!options.BnetPort || !options.HttpsPort || options.BnetPort == options.HttpsPort ||
        options.Certificate.empty() || options.PrivateKey.empty() || options.Database.User.empty() ||
        options.Database.Database.empty())
        Invalid();

    std::string port = ":" + std::to_string(options.HttpsPort);
    if (options.Origin != "https://localhost" + port && options.Origin != "https://127.0.0.1" + port)
        Invalid();

    if (options.Database.SharedMemoryName.empty())
    {
        if (options.Database.Host.empty() || options.Database.CertificateAuthority.empty())
            Invalid();
    }
    else
    {
#ifdef _WIN32
        if ((!options.Database.Host.empty() && options.Database.Host != "localhost") ||
            seen.contains("--db-port") || !options.Database.CertificateAuthority.empty())
            Invalid();
        options.Database.Host = "localhost";
#else
        Invalid();
#endif
    }
    return options;
}
}
