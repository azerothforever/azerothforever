/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernAuthRepository.h"
#include "test_srp2_client.h"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace Forever::Bnet;

void Check(bool success, char const* message)
{
    if (!success)
        throw std::runtime_error(message);
}

std::string Env(char const* name)
{
    auto* value = std::getenv(name);
    if (!value || !*value)
        throw std::runtime_error("Missing isolated database test context");
    return value;
}

int main()
{
    try
    {
        ModernDbOptions options;
        options.Host = "localhost";
        options.User = "root";
        options.Password = Env("AF_AUTH_TEST_PASSWORD");
        options.Database = Env("AF_AUTH_TEST_DATABASE");
        options.SharedMemoryName = Env("AF_AUTH_TEST_MEMORY");
        Check(options.Database == "af_modern_test" && options.SharedMemoryName.starts_with("AFModernTest_"),
            "Refusing non-isolated database fixture");
        ModernMysqlLibrary library;
        auto first = std::make_shared<ModernAuthRepository>(options);
        auto second = std::make_shared<ModernAuthRepository>(options);
        first->ValidateSchema();
        Check(first->LoadRealmCatalog().empty(), "default database realm catalog is not empty");
        constexpr std::string_view Password = "SyntheticFixtureOnly-DoNotUse";
        auto account = first->AccountByLogin("SYNTHETIC@LOCAL");
        Check(account && account->Enabled && account->Id && first->AccountActive(account->Id) &&
            !first->AccountByLogin("UNKNOWN@LOCAL"), "prepared account query failed");
        Check(account->Credentials.PasswordVerifier == Srp2::DeriveVerifier(Srp2::UsernameDigest(account->Login),
            Password, account->Credentials.PasswordSalt), "DB verifier mapping differs");
        auto games = first->GameAccounts(account->Id);
        Check(games.size() == 1 && games[0].DisplayName == "SyntheticWoW" && games[0].Id && games[0].Region == 2,
            "explicit game mapping or blocked legacy account filtering failed");

        LocalLoginService login([first](std::string_view name) { return first->AccountByLogin(name); },
            [first](std::uint64_t id) { return first->AccountActive(id); }, std::chrono::seconds(60), 256, first);
        auto now = LoginTicketStore::Clock::now();
        auto challenge = login.Begin("synthetic", now);
        Check(bool(challenge), "database-backed modern challenge failed");
        auto proof = TestSrp2::Prove(*challenge, Password);
        auto success = login.Complete(challenge->SessionId, "SYNTHETIC@LOCAL", proof.PublicA, proof.M1, now);
        Check(success && success->ServerProof == proof.M2, "database-backed modern proof failed");
        Check(first->Lookup(success->Ticket, now) == account->Id && second->Lookup(success->Ticket, now) == account->Id,
            "persistent ticket not visible cross-connection");
        std::optional<LoginTicketBackend::AccountId> a, b;
        std::exception_ptr leftError, rightError;
        std::jthread left([&]
        {
            try { a = login.ConsumeTicket(success->Ticket, now); }
            catch (...) { leftError = std::current_exception(); }
        });
        std::jthread right([&]
        {
            try { b = second->Consume(success->Ticket, now); }
            catch (...) { rightError = std::current_exception(); }
        });
        left.join();
        right.join();
        if (leftError) std::rethrow_exception(leftError);
        if (rightError) std::rethrow_exception(rightError);
        Check((a == account->Id) != (b == account->Id) && !first->Lookup(success->Ticket, now),
            "persistent ticket consumed more than once or not consumed");
        auto revoke = first->IssueForVerifiedAccount(account->Id, now);
        Check(revoke && second->Revoke(*revoke) && !first->Consume(*revoke, now), "persistent ticket revocation failed");
        Check(!first->IssueForVerifiedAccount(0, now), "invalid account issued persistent ticket");

        options.SharedMemoryName.clear();
        options.CertificateAuthority.clear();
        bool rejected = false;
        try { ModernAuthRepository insecure(options); }
        catch (std::invalid_argument const&) { rejected = true; }
        Check(rejected, "MySQL TCP without verified CA accepted");
        std::cout << "Native MySQL repository: prepared account lookup, authorized game mapping, dynamic SRP to persistent ticket, cross-connection atomic consume and secure transport passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
