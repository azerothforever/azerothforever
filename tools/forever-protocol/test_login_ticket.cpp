/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "LoginTicketStore.h"
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <thread>

using Forever::Bnet::LoginTicketStore;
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
        LoginTicketStore store(30s, 2);
        auto now = LoginTicketStore::Clock::now();
        Check(!store.IssueForVerifiedAccount(0, now), "invalid account issued ticket");
        auto first = store.IssueForVerifiedAccount(100, now);
        auto second = store.IssueForVerifiedAccount(200, now);
        Check(first && second && *first != *second, "ticket randomness/issuance failed");
        Check(first->size() == 43 && first->starts_with("TC-"), "ticket format incorrect");
        Check(!store.IssueForVerifiedAccount(300, now), "capacity exceeded");
        Check(store.Lookup(*first, now) == 100 && store.Lookup(*second, now) == 200, "account binding failed");
        std::string tampered = *first;
        tampered.back() = tampered.back() == 'A' ? 'B' : 'A';
        Check(!store.Lookup(tampered, now) && !store.Consume("LC-" + first->substr(3), now),
            "tampered or wrong token type accepted");
        Check(store.Lookup(*first, now + 29s) == 100, "ticket expired early");
        Check(!store.Lookup(*first, now + 30s) && !store.Consume(*second, now + 30s), "expired ticket accepted");

        auto replacement = store.IssueForVerifiedAccount(300, now + 30s);
        Check(replacement && store.Lookup(*replacement, now + 30s) == 300, "expiry did not free capacity");
        Check(store.Revoke(*replacement) && !store.Revoke(*replacement) && !store.Lookup(*replacement, now + 30s),
            "revoked ticket accepted");

        auto racing = store.IssueForVerifiedAccount(400, now + 30s);
        Check(bool(racing), "race ticket issuance failed");
        std::atomic<int> successful{0};
        auto redeem = [&]
        {
            if (store.Consume(*racing, now + 31s) == 400)
                ++successful;
        };
        std::jthread a(redeem), b(redeem);
        a.join();
        b.join();
        Check(successful == 1 && !store.Lookup(*racing, now + 31s), "concurrent double consumption accepted");
        Check(!store.Consume(*racing, now + 31s), "consumed ticket replayed");

        bool rejected = false;
        try
        {
            LoginTicketStore invalid(0s, 1);
        }
        catch (std::invalid_argument const&)
        {
            rejected = true;
        }
        Check(rejected, "zero TTL accepted");
        std::cout << "Login tickets: format, account, expiry, revocation, capacity and atomic one-use passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
