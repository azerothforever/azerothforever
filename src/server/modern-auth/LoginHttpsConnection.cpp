/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "LoginHttpsConnection.h"
#include "../shared/Network/BoundedDispatch.h"
#include <boost/asio/post.hpp>
#include <boost/asio/bind_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <openssl/crypto.h>
#include <stdexcept>
#include <utility>

namespace Forever::Bnet
{
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace ssl = asio::ssl;

LoginHttpsConnection::LoginHttpsConnection(asio::ip::tcp::socket socket, ssl::context& context,
    LocalLoginHttp& router, std::chrono::steady_clock::duration timeout, BoundedDispatch* worker)
    : _stream(std::move(socket), context), _strand(asio::make_strand(_stream.get_executor())),
      _dispatchDeadline(_strand), _router(router), _worker(worker), _timeout(timeout)
{
    if (timeout <= std::chrono::steady_clock::duration::zero())
        throw std::invalid_argument("Invalid HTTPS login timeout");
}

LoginHttpsConnection::~LoginHttpsConnection()
{
    WipeRequest();
    WipeResponse();
}

void LoginHttpsConnection::Stop()
{
    asio::dispatch(_strand, [self = shared_from_this()] { self->Close(); });
}

void LoginHttpsConnection::Start()
{
    asio::dispatch(_strand, [self = shared_from_this()]
    {
        if (self->_started || self->_closed)
            return;
        self->_started = true;
        boost::system::error_code error;
        auto endpoint = beast::get_lowest_layer(self->_stream).socket().remote_endpoint(error);
        if (error)
            return self->Close();
        try
        {
            self->_remoteAddress = endpoint.address().to_string();
        }
        catch (std::exception const&)
        {
            return self->Close();
        }
        beast::get_lowest_layer(self->_stream).expires_after(self->_timeout);
        self->_stream.async_handshake(ssl::stream_base::server, asio::bind_executor(self->_strand,
            [self](boost::system::error_code const& handshakeError)
            {
                if (handshakeError || self->_closed)
                    return self->Close();
                self->Read();
            }));
    });
}

void LoginHttpsConnection::Read()
{
    _parser.emplace();
    _parser->body_limit(LocalLoginHttp::BodyLimit);
    _parser->header_limit(LocalLoginHttp::HeaderLimit);
    beast::get_lowest_layer(_stream).expires_after(_timeout);
    http::async_read(_stream, _buffer, *_parser, asio::bind_executor(_strand,
        [self = shared_from_this()](boost::system::error_code const& error, std::size_t)
        {
            if (self->_closed)
                return;
            if (error == http::error::end_of_stream)
                return self->Shutdown();
            if (error)
                return self->Close();
            self->Respond();
        }));
}

void LoginHttpsConnection::Respond()
{
    if (_worker)
    {
        _dispatchDeadline.expires_after(_timeout);
        _dispatchDeadline.async_wait([self = shared_from_this()](boost::system::error_code const& error)
        {
            if (!error)
                self->Close();
        });
        // The parser and address remain owned by self until the job has completed.
        if (!_worker->TryPost([self = shared_from_this()]
        {
            std::optional<LocalLoginHttp::Response> response;
            try
            {
                if (!self->_cancelled.load())
                    response.emplace(self->_router.Handle(self->_parser->get(), self->_remoteAddress,
                        LoginTicketStore::Clock::now()));
            }
            catch (...) { }
            asio::post(self->_strand, [self, response = std::move(response)]() mutable
            {
                self->CompleteResponse(std::move(response));
            });
        }))
        {
            Close();
        }
        return;
    }

    std::optional<LocalLoginHttp::Response> response;
    try { response.emplace(_router.Handle(_parser->get(), _remoteAddress, LoginTicketStore::Clock::now())); }
    catch (...) { }
    CompleteResponse(std::move(response));
}

void LoginHttpsConnection::CompleteResponse(std::optional<LocalLoginHttp::Response> response)
{
    try { _dispatchDeadline.cancel(); }
    catch (boost::system::system_error const&) { }
    WipeRequest();
    _parser.reset();
    if (_closed || !response)
    {
        if (response)
            OPENSSL_cleanse(response->body().data(), response->body().size());
        return Close();
    }
    _response = std::move(response);
    if (++_requests >= 32)
        _response->keep_alive(false);
    beast::get_lowest_layer(_stream).expires_after(_timeout);
    http::async_write(_stream, *_response, asio::bind_executor(_strand,
        [self = shared_from_this()](boost::system::error_code const& error, std::size_t)
        {
            if (error || self->_closed)
                return self->Close();
            bool keepAlive = self->_response->keep_alive();
            self->WipeResponse();
            self->_response.reset();
            if (keepAlive)
                self->Read();
            else
                self->Shutdown();
        }));
}

void LoginHttpsConnection::Shutdown()
{
    beast::get_lowest_layer(_stream).expires_after(_timeout);
    _stream.async_shutdown(asio::bind_executor(_strand,
        [self = shared_from_this()](boost::system::error_code const&)
        {
            self->Close();
        }));
}

void LoginHttpsConnection::Close()
{
    if (_closed)
        return;
    _closed = true;
    _cancelled.store(true);
    try { _dispatchDeadline.cancel(); }
    catch (boost::system::system_error const&) { }
    boost::system::error_code ignored;
    beast::get_lowest_layer(_stream).socket().close(ignored);
    // Outstanding reads, writes and worker jobs retain self. Wipe only after completion/destruction.
}

void LoginHttpsConnection::WipeRequest()
{
    if (_parser)
    {
        auto& body = _parser->get().body();
        OPENSSL_cleanse(body.data(), body.size());
    }
}

void LoginHttpsConnection::WipeResponse()
{
    if (_response)
    {
        auto& body = _response->body();
        OPENSSL_cleanse(body.data(), body.size());
    }
}
}
