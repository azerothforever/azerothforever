/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_RPC_CONNECTION_H
#define AZEROTHFOREVER_BNET_RPC_CONNECTION_H

#include "BnetRpcFrame.h"
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Forever::Bnet
{
class BoundedDispatch;

void ConfigureServerTls(boost::asio::ssl::context& context, std::string const& certificateChain,
    std::string const& privateKey);

// One TLS transport, not account authentication. A dispatcher must perform its own
// service, account and session authorization. No listener is opened by this component.
class BnetRpcConnection : public std::enable_shared_from_this<BnetRpcConnection>
{
public:
    using Bytes = std::vector<std::uint8_t>;
    using Handler = std::function<std::optional<Bytes>(RpcFrame const&)>;

    // nullopt closes; engaged empty handles without reply. A nonempty reply must contain one or two complete frames.
    BnetRpcConnection(boost::asio::ip::tcp::socket socket, boost::asio::ssl::context& context, Handler handler,
        std::chrono::steady_clock::duration timeout = std::chrono::seconds(10), BoundedDispatch* worker = nullptr);
    ~BnetRpcConnection();
    void Start();
    void Stop();

private:
    void ArmDeadline();
    void ReadFrame();
    void ReadMore(std::size_t offset);
    void Dispatch(RpcFrame const& frame);
    void CompleteDispatch(std::optional<Bytes> output);
    void Close();

    boost::asio::ssl::stream<boost::asio::ip::tcp::socket> _stream;
    boost::asio::strand<boost::asio::any_io_executor> _strand;
    boost::asio::steady_timer _deadline;
    Handler _handler;
    BoundedDispatch* _worker;
    std::atomic_bool _cancelled = false;
    std::chrono::steady_clock::duration _timeout;
    Bytes _input;
    Bytes _output;
    bool _started = false;
    bool _closed = false;
};
}

#endif
