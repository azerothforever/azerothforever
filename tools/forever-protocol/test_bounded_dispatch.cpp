/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BoundedDispatch.h"
#include <atomic>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

using Forever::Bnet::BoundedDispatch;
using namespace std::chrono_literals;

void Check(bool condition, char const* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

int main()
{
    try
    {
        std::promise<void> running, release;
        auto started = running.get_future();
        auto released = release.get_future().share();
        std::atomic<unsigned> finished = 0;
        BoundedDispatch dispatch(1, 2);
        bool accepted = dispatch.TryPost([&]
        {
            running.set_value();
            released.wait_for(5s);
            ++finished;
        });
        bool began = started.wait_for(5s) == std::future_status::ready;
        bool queued = dispatch.TryPost([&] { ++finished; throw std::runtime_error("test"); });
        bool overflow = dispatch.TryPost([&] { ++finished; });
        dispatch.StopAccepting();
        bool afterStop = dispatch.TryPost([&] { ++finished; });
        release.set_value();
        dispatch.Join();
        Check(accepted && began && queued && !overflow && !afterStop && finished == 2, "bounded job drain");
        bool invalid = false;
        try { BoundedDispatch bad(0, 1); }
        catch (std::invalid_argument const&) { invalid = true; }
        Check(invalid, "invalid capacity accepted");

        BoundedDispatch reusable(1, 1);
        std::promise<void> first;
        auto done = first.get_future();
        Check(reusable.TryPost([&] { first.set_value(); }), "first job rejected");
        Check(done.wait_for(5s) == std::future_status::ready, "first job stalls");
        std::promise<void> second;
        auto secondDone = second.get_future();
        auto deadline = std::chrono::steady_clock::now() + 5s;
        bool reused = false;
        while (std::chrono::steady_clock::now() < deadline && !reused)
        {
            reused = reusable.TryPost([&] { second.set_value(); });
            if (!reused) std::this_thread::yield();
        }
        Check(reused && secondDone.wait_for(5s) == std::future_status::ready, "worker capacity not restored");
        reusable.Join();
        std::cout << "Bounded authentication worker queue and drain passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
