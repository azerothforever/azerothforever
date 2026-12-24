/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BOUNDED_DISPATCH_H
#define AZEROTHFOREVER_BOUNDED_DISPATCH_H

#include <boost/asio/post.hpp>
#include <boost/asio/thread_pool.hpp>
#include <cstddef>
#include <functional>
#include <mutex>
#include <stdexcept>

namespace Forever::Bnet
{
// The cap counts queued and running jobs. Stop accepting before joining.
// The owner must join outside the pool itself and keep job dependencies alive.
class BoundedDispatch
{
public:
    using Job = std::function<void()>;

    BoundedDispatch(std::size_t threads, std::size_t capacity)
        : _capacity(Validate(threads, capacity)), _pool(threads) { }

    ~BoundedDispatch() { Join(); }
    BoundedDispatch(BoundedDispatch const&) = delete;
    BoundedDispatch& operator=(BoundedDispatch const&) = delete;

    bool TryPost(Job job)
    {
        if (!job)
            return false;
        std::lock_guard lock(_mutex);
        if (!_accepting || _pending >= _capacity)
            return false;
        ++_pending;
        try
        {
            boost::asio::post(_pool, [this, job = std::move(job)]() mutable
            {
                try { job(); }
                catch (...) { /* the job owns its failure reporting */ }
                std::lock_guard complete(_mutex);
                --_pending;
            });
        }
        catch (...)
        {
            --_pending;
            return false;
        }
        return true;
    }

    void StopAccepting()
    {
        std::lock_guard lock(_mutex);
        _accepting = false;
    }

    void Join()
    {
        StopAccepting();
        _pool.join();
    }

private:
    static std::size_t Validate(std::size_t threads, std::size_t capacity)
    {
        if (!threads || capacity < threads)
            throw std::invalid_argument("Invalid authentication worker capacity");
        return capacity;
    }

    std::size_t const _capacity;
    std::mutex _mutex;
    std::size_t _pending = 0;
    bool _accepting = true;
    boost::asio::thread_pool _pool;
};
}

#endif
