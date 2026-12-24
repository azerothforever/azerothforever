/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_LOGIN_HTTPS_CONNECTION_H
#define AZEROTHFOREVER_BNET_LOGIN_HTTPS_CONNECTION_H

#include "LocalLoginHttp.h"
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/strand.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/ssl.hpp>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace Forever::Bnet
{
class BoundedDispatch;

// One accepted TLS socket. No listener or credentials are opened/created by this component.
class LoginHttpsConnection : public std::enable_shared_from_this<LoginHttpsConnection>
{
public:
    LoginHttpsConnection(boost::asio::ip::tcp::socket socket, boost::asio::ssl::context& context,
        LocalLoginHttp& router, std::chrono::steady_clock::duration timeout = std::chrono::seconds(10), BoundedDispatch* worker = nullptr);
    ~LoginHttpsConnection();
    void Start();

private:
    void Read();
    void Respond();
    void CompleteResponse(std::optional<LocalLoginHttp::Response> response);
    void Shutdown();
    void Close();
    void WipeRequest();
    void WipeResponse();

    boost::beast::ssl_stream<boost::beast::tcp_stream> _stream;
    boost::asio::strand<boost::asio::any_io_executor> _strand;
    boost::asio::steady_timer _dispatchDeadline;
    LocalLoginHttp& _router;
    BoundedDispatch* _worker;
    std::atomic_bool _cancelled = false;
    bool _dispatchInFlight = false;
    std::chrono::steady_clock::duration _timeout;
    boost::beast::flat_buffer _buffer{ LocalLoginHttp::BodyLimit + LocalLoginHttp::HeaderLimit + 1024 };
    std::optional<boost::beast::http::request_parser<boost::beast::http::string_body>> _parser;
    std::optional<LocalLoginHttp::Response> _response;
    std::string _remoteAddress;
    unsigned _requests = 0;
    bool _started = false;
    bool _closed = false;
};
}

#endif
