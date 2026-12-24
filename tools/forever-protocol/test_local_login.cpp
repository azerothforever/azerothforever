/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "LocalLoginService.h"
#include "test_srp2_client.h"
#include <iostream>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>

using namespace Forever::Bnet;
using namespace std::chrono_literals;

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

int main()
{
    try
    {
        constexpr std::string_view Password = "SyntheticLocalOnly-NotARealAccount";
        std::mutex accountsMutex;
        std::map<std::string, LocalAccount, std::less<>> accounts;
        accounts.emplace("ALPHA@LOCAL", LocalAccount{ 101, "ALPHA@LOCAL",
            Srp2::Register(Srp2::UsernameDigest("ALPHA@LOCAL"), Password), true });
        accounts.emplace("BETA@LOCAL", LocalAccount{ 202, "BETA@LOCAL",
            Srp2::Register(Srp2::UsernameDigest("BETA@LOCAL"), "SyntheticBetaOnly"), true });
        auto lookup = [&](std::string_view login) -> std::optional<LocalAccount>
        {
            std::lock_guard lock(accountsMutex);
            auto it = accounts.find(login);
            if (it == accounts.end())
                return {};
            return it->second;
        };
        auto active = [&](std::uint64_t id)
        {
            std::lock_guard lock(accountsMutex);
            for (auto const& entry : accounts)
                if (entry.second.Id == id)
                    return entry.second.Enabled;
            return false;
        };
        LocalLoginService service(lookup, active, 30s, 2);
        auto now = LoginTicketStore::Clock::now();
        auto begin = [&](std::string_view login, auto when)
        {
            auto result = service.Begin(login, when);
            Check(bool(result), "expected local challenge unavailable");
            return *result;
        };
        auto complete = [&](LoginChallengeReply const& challenge, std::string_view login,
            TestSrp2::ClientProof const& proof, auto when)
        {
            return service.Complete(challenge.SessionId, login, proof.PublicA, proof.M1, when);
        };
        Check(!service.Begin("someone@battle.net", now) && !service.Begin("", now) &&
            !service.Begin("A B", now), "invalid local identity accepted");
        Check(NormalizeLocalLogin("aLpHa@local") == "ALPHA@LOCAL", "local normalization failed");

        auto challenge = begin("alpha", now);
        Check(challenge.SessionId.starts_with("LC-") && challenge.Username == Srp2::UsernameDigest("ALPHA@LOCAL"),
            "challenge identity failed");
        auto proof = TestSrp2::Prove(challenge, Password);
        auto success = complete(challenge, "ALPHA@local", proof, now);
        Check(success && success->ServerProof == proof.M2 && success->Ticket.starts_with("TC-"), "verified SRP2 login failed");
        Check(!complete(challenge, "alpha", proof, now), "challenge replay accepted");
        Check(service.LookupTicket(success->Ticket, now) == 101 && service.ConsumeTicket(success->Ticket, now) == 101 &&
            !service.ConsumeTicket(success->Ticket, now), "ticket binding or replay failed");

        challenge = begin("alpha", now);
        auto wrong = TestSrp2::Prove(challenge, "SyntheticWrongPassword");
        Check(!complete(challenge, "alpha", wrong, now) &&
            !complete(challenge, "alpha", TestSrp2::Prove(challenge, Password), now), "wrong proof retry accepted");
        challenge = begin("alpha", now);
        proof = TestSrp2::Prove(challenge, Password);
        Check(!complete(challenge, "beta", proof, now) && !complete(challenge, "alpha", proof, now),
            "mismatched account challenge reused");
        challenge = begin("alpha", now);
        proof = TestSrp2::Prove(challenge, Password);
        Check(!complete(challenge, "alpha", proof, now + 30s), "expired challenge accepted");

        auto dummy = begin("unknown", now + 30s);
        auto dummy2 = begin("unknown@LOCAL", now + 30s);
        Check(dummy.Salt == dummy2.Salt && dummy.PublicB != dummy2.PublicB && dummy.SessionId != dummy2.SessionId,
            "dummy cannot emulate stable salt and random challenge");
        Check(!service.Begin("alpha", now + 30s), "pending capacity exceeded");
        auto dummyProof = TestSrp2::Prove(dummy, Password);
        Check(!complete(dummy, "unknown", dummyProof, now + 30s), "dummy account issued a ticket");
        challenge = begin("alpha", now + 60s);
        proof = TestSrp2::Prove(challenge, Password);
        accounts.at("ALPHA@LOCAL").Enabled = false;
        Check(!complete(challenge, "alpha", proof, now + 60s), "disabled account issued a ticket");
        accounts.at("ALPHA@LOCAL").Enabled = true;

        challenge = begin("alpha", now + 60s);
        proof = TestSrp2::Prove(challenge, Password);
        auto original = accounts.at("ALPHA@LOCAL").Credentials;
        accounts.at("ALPHA@LOCAL").Credentials = Srp2::Register(Srp2::UsernameDigest("ALPHA@LOCAL"), "SyntheticChanged");
        Check(!complete(challenge, "alpha", proof, now + 60s), "stale verifier issued a ticket");
        accounts.at("ALPHA@LOCAL").Credentials = original;

        challenge = begin("alpha", now + 60s);
        proof = TestSrp2::Prove(challenge, Password);
        std::optional<LoginSuccess> a, b;
        std::jthread left([&] { a = complete(challenge, "alpha", proof, now + 60s); });
        std::jthread right([&] { b = complete(challenge, "alpha", proof, now + 60s); });
        left.join();
        right.join();
        Check(a.has_value() != b.has_value(), "concurrent challenge completion not one-use");
        auto ticket = (a ? a : b)->Ticket;
        accounts.at("ALPHA@LOCAL").Enabled = false;
        Check(!service.LookupTicket(ticket, now + 60s), "disabled account ticket visible");
        accounts.at("ALPHA@LOCAL").Enabled = true;
        Check(!service.ConsumeTicket(ticket, now + 60s), "revoked ticket became usable");

        std::cout << "Local login: independent dynamic SRP2, identity, dummy, expiry, replay, revocation passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
