/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_MODERN_WORLD_CONNECTION_H
#define AZEROTHFOREVER_MODERN_WORLD_CONNECTION_H

#include "ModernWorldAuthGate.h"
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>
#include <atomic>
#include <chrono>

namespace Forever::Bnet { class BoundedDispatch; }

namespace Forever::World
{
// One accepted World TCP socket. No listening endpoint or default authentication trust.
// Worker and any handler/authentication dependencies must outlive connection shutdown/drain.
class ModernWorldConnection : public std::enable_shared_from_this<ModernWorldConnection>
{
public:
    using Bytes = RecordCipher::Bytes;
    using Handler = std::function<std::optional<Bytes>(WorldIdentity, std::span<std::uint8_t const>)>;

    // Handler receives the authenticated identity copy and GCM plaintext (including opcode); nullopt closes,
    // engaged empty means no reply. The handler executes on bounded worker, never the IO strand.
    // An active job may finish after cancellation; its response is discarded. Writes need their own transaction policy.
    ModernWorldConnection(boost::asio::ip::tcp::socket socket, std::unique_ptr<ModernWorldAuthGate> gate,
        Bnet::BoundedDispatch& worker, Handler handler,
        std::chrono::steady_clock::duration timeout = std::chrono::seconds(10));
    ~ModernWorldConnection();

    void Start();
    void Stop();

private:
    enum class AfterWrite { Greeting, Frame };
    void ArmDeadline();
    void Write(Bytes output, AfterWrite next = AfterWrite::Frame);
    void ReadGreeting();
    void ReadFrame();
    void DispatchFrame();
    void CompleteAuth(std::optional<Bytes> reply);
    void CompleteGameplay(std::optional<Bytes> reply);
    void Close();

    boost::asio::ip::tcp::socket _socket;
    boost::asio::strand<boost::asio::any_io_executor> _strand;
    boost::asio::steady_timer _deadline;
    std::unique_ptr<ModernWorldAuthGate> _gate;
    Bnet::BoundedDispatch& _worker;
    Handler _handler;
    std::chrono::steady_clock::duration _timeout;
    Bytes _input;
    Bytes _output;
    std::atomic_bool _cancelled = false;
    bool _started = false;
    bool _closed = false;
    bool _authInFlight = false;
};
}

#endif
