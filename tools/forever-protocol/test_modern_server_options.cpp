/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernServerOptions.h"
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace Forever::Bnet;
using Args = std::vector<std::string_view>;

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void Reject(Args const& args)
{
    try
    {
        (void)ParseModernServerOptions(args);
    }
    catch (std::invalid_argument const&) { return; }
    throw std::runtime_error("invalid options accepted");
}

int main()
{
    try
    {
        Check(ParseModernServerOptions(Args{"--help"}).Mode == ModernServerOptions::Action::Help, "help");
        Check(ParseModernServerOptions(Args{"--version"}).Mode == ModernServerOptions::Action::Version, "version");
        Reject({});
        Args base = {"--bnet-port","1119","--https-port","8443","--https-origin","https://localhost:8443",
            "--cert","cert.pem","--key","key.pem","--db-host","db.local","--db-user","modern",
            "--db-name","auth","--db-ca","ca.pem"};
        auto options = ParseModernServerOptions(base);
        Check(options.BnetPort == 1119 && options.HttpsPort == 8443 && options.Database.Password.empty() &&
            options.Database.Port == 3306 && options.Database.CertificateAuthority == "ca.pem", "valid secure configuration");
        for (auto invalidPort : {"0","65536","-1","12junk","1119"})
        {
            auto bad = base; bad[3] = invalidPort;
            Reject(bad);
        }
        for (auto invalidOrigin : {"http://localhost:8443","https://localhost:3333","https://localhost:8443/",
            "https://user@localhost:8443","https://other.example:8443","https://localhost:8443?x=1"})
        {
            auto bad = base; bad[5] = invalidOrigin;
            Reject(bad);
        }
        auto ip = base; ip[5] = "https://127.0.0.1:8443";
        Check(ParseModernServerOptions(ip).Origin == ip[5], "loopback IP origin");
        auto bad = base; bad.pop_back(); Reject(bad);
        bad.pop_back(); Reject(bad);
        bad = base; bad.insert(bad.end(), {"--cert","second.pem"}); Reject(bad);
        bad = base; bad.insert(bad.end(), {"--password","not-a-real-password"}); Reject(bad);
        bad = base; bad[9] = "--unexpected"; Reject(bad);
        bad = base; bad.insert(bad.end(), {"--db-shared-memory","UniqueSyntheticTest"}); Reject(bad);
        bad = base; bad[11] = "localhost"; bad.resize(bad.size() - 2);
        bad.insert(bad.end(), {"--db-shared-memory","UniqueSyntheticTest"});
#ifdef _WIN32
        Check(ParseModernServerOptions(bad).Database.SharedMemoryName == "UniqueSyntheticTest", "explicit shared memory");
        bad.insert(bad.end(), {"--db-port","3306"}); Reject(bad);
#else
        Reject(bad);
#endif
        std::cout << "Modern local server option validation passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
