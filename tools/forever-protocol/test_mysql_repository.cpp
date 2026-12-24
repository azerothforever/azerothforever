/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernAuthRepository.h"
#include "ModernCharacterRosterRepository.h"
#include "test_srp2_client.h"
#include <array>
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

void CheckCharacterRoster(ModernDbOptions options)
{
    options.Database = Env("AF_ROSTER_TEST_DATABASE");
    options.User = Env("AF_ROSTER_TEST_USER");
    options.Password = Env("AF_ROSTER_TEST_PASSWORD");
    Check(options.Database == "af_modern_characters_test" && options.User == "af_roster_readonly" &&
        options.SharedMemoryName.starts_with("AFModernTest_"), "refusing non-isolated roster fixture");

    ModernCharacterRosterRepository roster(options);
    roster.ValidateSchema();
    WorldGrantBinding a{101, 201, 0x46010046, 2, 71619, 0x57696E, 0x783634, 0x576F57};
    auto rows = roster.List(a);
    Check(rows && rows->size() == 3 && (*rows)[0].Name == "Beta" && (*rows)[0].Guid[0] == 1 &&
        (*rows)[1].Name == "\xe4\xb8\xad\xe6\x96\x87" && (*rows)[1].Guid[0] == 2 &&
        (*rows)[2].Name == "Alpha" && (*rows)[2].Position == 2 && (*rows)[2].Level == 1 &&
        (*rows)[2].Race == 1 && (*rows)[2].Class == 1 && (*rows)[2].Guid.back() == 12,
        "isolated roster ordering, UTF8, metadata or cross-scope filtering failed");
    auto only = [&](WorldGrantBinding identity, std::string_view name)
    {
        auto result = roster.List(identity);
        Check(result && result->size() == 1 && result->front().Name == name, "roster owner scope mismatch");
    };
    auto scope = a;
    scope.BnetAccount = 102; scope.GameAccount = 202;
    only(scope, "Other");
    scope = a; scope.GameAccount = 203;
    only(scope, "OtherGame");
    scope = a; scope.BnetAccount = 103;
    only(scope, "OtherBnet");
    scope = a; ++scope.RealmAddress;
    only(scope, "OtherRealm");
    scope = a; ++scope.GameRegion;
    only(scope, "OtherRegion");

    scope = a; scope.BnetAccount = 999; scope.GameAccount = 999;
    auto empty = roster.List(scope);
    Check(empty && empty->empty(), "legitimate empty roster not distinguished");
    scope = a; scope.GameAccount = 0;
    Check(!roster.List(scope), "zero game account accepted");
    scope = a; scope.Build = 71542;
    Check(!roster.List(scope), "wrong build roster scope accepted");
    scope = a; scope.BnetAccount = 200; scope.GameAccount = 300;
    Check(!roster.List(scope), "oversized roster silently truncated");
    for (std::uint32_t offset = 0; offset < 4; ++offset)
    {
        scope = a; scope.BnetAccount = 300 + offset; scope.GameAccount = 400 + offset;
        Check(!roster.List(scope), "invalid UTF8 or NUL roster name accepted");
    }
    rows = roster.List(a);
    Check(rows && rows->size() == 3, "roster connection unusable after rejected rows");

    auto makeGuid = [](std::uint8_t id)
    {
        Forever::World::ModernGuid guid{};
        guid[0] = id;
        guid.back() = 12;
        return guid;
    };
    auto location = roster.ReadLocation(a, makeGuid(1));
    Check(location && location->Identity == a && location->Guid == makeGuid(1) && location->Map == 1 &&
        location->Revision == 7 && location->Position == Forever::World::WorldPosition{1.25f, -2.5f, 3.75f, 0.5f},
        "scoped character saved position mismatch");
    auto candidate = Forever::World::EncodeWorldInitialization({location->Map, location->Position, 17});
    std::array<std::uint8_t, 24> expected{1, 0, 0, 0, 0, 0, 0xA0, 0x3F, 0, 0, 0x20, 0xC0,
        0, 0, 0x70, 0x40, 0, 0, 0, 0x3F, 17, 0, 0, 0};
    Check(candidate == expected, "saved location candidate wire mismatch");
    Check(!roster.ReadLocation(a, makeGuid(2)) && !roster.ReadLocation(a, makeGuid(3)) &&
        !roster.ReadLocation(a, makeGuid(4)) && !roster.ReadLocation(a, {}) &&
        !roster.ReadLocation(a, makeGuid(99)), "missing, stale or foreign location accepted");
    scope = a; scope.BnetAccount = 102;
    Check(!roster.ReadLocation(scope, makeGuid(1)) && !roster.ReadLocation(scope, makeGuid(3)),
        "foreign Bnet or stale location owner accepted");
    scope = a; scope.GameAccount = 203;
    Check(!roster.ReadLocation(scope, makeGuid(1)), "foreign game account accepted");
    scope = a; ++scope.GameRegion;
    Check(!roster.ReadLocation(scope, makeGuid(1)), "foreign region accepted");
    scope = a; scope.Build = 71542;
    Check(!roster.ReadLocation(scope, makeGuid(1)), "wrong build accepted");
    scope = a; ++scope.RealmAddress;
    auto otherRealm = roster.ReadLocation(scope, makeGuid(1));
    Check(otherRealm && otherRealm->Identity == scope && otherRealm->Map == 3 && otherRealm->Revision == 11 &&
        !roster.ReadLocation(scope, makeGuid(3)), "same GUID in independent realm was confused");
    scope = a; scope.BnetAccount = 102; scope.GameAccount = 202;
    auto otherOwner = roster.ReadLocation(scope, makeGuid(4));
    Check(otherOwner && otherOwner->Identity == scope && otherOwner->Map == 2 && otherOwner->Revision == 9,
        "independent owner's saved location mismatch");
    auto repeated = roster.ReadLocation(a, makeGuid(1));
    Check(repeated && repeated->Revision == 7, "location read mutated saved state");
    std::cout << "Isolated position: exact owner/GUID, non-stale scope, location absence and 24-byte candidate passed\n";

    options.Database = Env("AF_AUTH_TEST_DATABASE");
    bool rejected = false;
    try
    {
        ModernCharacterRosterRepository wrong(options);
        wrong.ValidateSchema();
    }
    catch (std::runtime_error const&) { rejected = true; }
    Check(rejected, "least-privilege roster account accessed auth schema");
    std::cout << "Isolated roster: four-field owner scope, stable order, UTF8, exact GUID, empty vs rejected, "
        "limit and SELECT-only account passed\n";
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
        CheckCharacterRoster(options);
        auto first = std::make_shared<ModernAuthRepository>(options);
        auto second = std::make_shared<ModernAuthRepository>(options);
        first->ValidateSchema();
        first->ValidateWorldGrantSchema();
        auto realms = first->LoadRealmCatalog();
        Check(realms.size() == 2 && realms[0].Address == 1174470726 && realms[0].GameRegion == 2,
            "explicit database realm catalog absent");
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

        WorldGrantBinding binding{account->Id, static_cast<std::uint32_t>(games[0].Id), 1174470726, 2, 71619,
            0x57696E, 0x783634, 0x576F57};
        std::string expired = "WG-" + std::string(40, 'A');
        Check(!first->LookupWorldGrant(expired) && !second->ConsumeWorldGrant(expired, binding), "expired World grant usable");
        WorldGrantBinding disabled = binding;
        disabled.BnetAccount = std::stoull(Env("AF_AUTH_TEST_DISABLED_ACCOUNT"));
        disabled.GameAccount = static_cast<std::uint32_t>(std::stoul(Env("AF_AUTH_TEST_DISABLED_GAME")));
        std::string disabledToken = "WG-" + std::string(40, 'B');
        Check(!first->LookupWorldGrant(disabledToken) && !second->ConsumeWorldGrant(disabledToken, disabled) &&
            !first->IssueWorldGrant(disabled), "disabled World binding authorized");
        auto bad = binding; bad.GameAccount = static_cast<std::uint32_t>(std::stoul(Env("AF_AUTH_TEST_BANNED_GAME")));
        Check(!first->IssueWorldGrant(bad), "banned game World grant issued");
        bad.GameAccount = static_cast<std::uint32_t>(std::stoul(Env("AF_AUTH_TEST_LOCKED_GAME")));
        Check(!first->IssueWorldGrant(bad), "locked game World grant issued");
        bad = binding; bad.Build = 71542;
        Check(!first->IssueWorldGrant(bad), "wrong World build authorized");
        bad = binding; bad.ClientType = 0;
        Check(!first->IssueWorldGrant(bad), "unknown World variant authorized");
        bad = binding; bad.GameRegion = 3;
        Check(!first->IssueWorldGrant(bad), "wrong World game region authorized");
        bad = binding; bad.RealmAddress = 1174470727;
        Check(!first->IssueWorldGrant(bad), "foreign region realm authorized");
        bad = binding; ++bad.BnetAccount;
        Check(!first->IssueWorldGrant(bad), "wrong World BNet owner authorized");

        auto grant = first->IssueWorldGrant(binding);
        Check(grant && first->LookupWorldGrant(*grant) == binding && second->LookupWorldGrant(*grant) == binding,
            "persistent World grant not visible on both connections");
        bad = binding; bad.ClientType = 0x576F5743;
        Check(!first->ConsumeWorldGrant(*grant, bad) && first->LookupWorldGrant(*grant) == binding,
            "mismatched client variant consumed grant");
        bool grantA = false, grantB = false;
        leftError = {}; rightError = {};
        std::jthread grantLeft([&]
        {
            try { grantA = first->ConsumeWorldGrant(*grant, binding); }
            catch (...) { leftError = std::current_exception(); }
        });
        std::jthread grantRight([&]
        {
            try { grantB = second->ConsumeWorldGrant(*grant, binding); }
            catch (...) { rightError = std::current_exception(); }
        });
        grantLeft.join(); grantRight.join();
        if (leftError) std::rethrow_exception(leftError);
        if (rightError) std::rethrow_exception(rightError);
        Check(grantA != grantB && !first->LookupWorldGrant(*grant) &&
            !first->ConsumeWorldGrant(*grant, binding), "World grant consumer not unique");
        auto revokedGrant = second->IssueWorldGrant(binding);
        Check(revokedGrant && first->RevokeWorldGrant(*revokedGrant) && !second->LookupWorldGrant(*revokedGrant) &&
            !second->ConsumeWorldGrant(*revokedGrant, binding), "revoked World grant usable");
        std::cout << "World grant: synthetic account/realm/variant binding, expiry, disabled/ban/lock, cross-connection single consume and revocation passed\n";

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
