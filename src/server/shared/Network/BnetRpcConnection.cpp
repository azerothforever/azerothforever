/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BnetRpcConnection.h"
#include "BoundedDispatch.h"
#include <boost/asio/post.hpp>
#include <boost/asio/bind_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <openssl/ssl.h>
#include <openssl/crypto.h>
#include <stdexcept>
#include <utility>

namespace Forever::Bnet
{
namespace asio = boost::asio;
namespace ssl = asio::ssl;
using boost::system::error_code;

void ConfigureServerTls(ssl::context& context, std::string const& certificateChain, std::string const& privateKey)
{
    if (SSL_CTX_set_min_proto_version(context.native_handle(), TLS1_2_VERSION) != 1)
        throw std::runtime_error("Failed to require TLS 1.2 or higher");
    SSL_CTX_set_options(context.native_handle(), SSL_OP_NO_COMPRESSION);
    context.use_certificate_chain_file(certificateChain);
    context.use_private_key_file(privateKey, ssl::context::pem);
    if (SSL_CTX_check_private_key(context.native_handle()) != 1)
        throw std::runtime_error("Server TLS certificate and key do not match");
}

BnetRpcConnection::BnetRpcConnection(asio::ip::tcp::socket socket, ssl::context& context, Handler handler,
    std::chrono::steady_clock::duration timeout, BoundedDispatch* worker)
    : _stream(std::move(socket), context), _strand(asio::make_strand(_stream.get_executor())),
      _deadline(_strand), _handler(std::move(handler)), _worker(worker), _timeout(timeout)
{
    if (!_handler || _timeout <= std::chrono::steady_clock::duration::zero())
        throw std::invalid_argument("BNet RPC connection requires a handler and positive timeout");
}

BnetRpcConnection::~BnetRpcConnection()
{
    if (!_input.empty())
        OPENSSL_cleanse(_input.data(), _input.size());
    if (!_output.empty())
        OPENSSL_cleanse(_output.data(), _output.size());
}

void BnetRpcConnection::Stop()
{
    asio::dispatch(_strand, [self = shared_from_this()] { self->Close(); });
}

void BnetRpcConnection::Start()
{
    asio::dispatch(_strand, [self = shared_from_this()]
    {
        if (self->_started || self->_closed)
            return;
        self->_started = true;
        self->ArmDeadline();
        self->_stream.async_handshake(ssl::stream_base::server, asio::bind_executor(self->_strand,
            [self](error_code const& error)
            {
                if (error || self->_closed)
                    return self->Close();
                self->ReadFrame();
            }));
    });
}

void BnetRpcConnection::ArmDeadline()
{
    _deadline.expires_after(_timeout);
    _deadline.async_wait([self = shared_from_this()](error_code const& error)
    {
        if (!error)
            self->Close();
    });
}

void BnetRpcConnection::ReadFrame()
{
    _input.resize(2);
    ArmDeadline();
    ReadMore(0);
}

void BnetRpcConnection::ReadMore(std::size_t offset)
{
    asio::async_read(_stream, asio::buffer(_input.data() + offset, _input.size() - offset),
        asio::bind_executor(_strand, [self = shared_from_this()](error_code const& error, std::size_t)
        {
            if (error || self->_closed)
                return self->Close();
            RpcFrame frame = DecodeRpcFrame(self->_input);
            if (frame.Status == FrameStatus::Invalid)
                return self->Close();
            if (frame.Status == FrameStatus::Complete)
                return self->Dispatch(frame);
            std::size_t oldSize = self->_input.size();
            // Only the bounded decoder determines the next exact read size.
            if (frame.RequiredBytes <= oldSize || frame.RequiredBytes > 2 + 65535 + MaxRpcPayloadBytes)
                return self->Close();
            self->_input.resize(frame.RequiredBytes);
            self->ReadMore(oldSize);
        }));
}

void BnetRpcConnection::Dispatch(RpcFrame const& frame)
{
    if (_worker)
    {
        ArmDeadline();
        // No further reads until completion. The captured connection owns frame's borrowed input.
        if (!_worker->TryPost([self = shared_from_this(), frame]
        {
            std::optional<Bytes> output;
            try
            {
                if (!self->_cancelled.load())
                    output = self->_handler(frame);
            }
            catch (...) { }
            asio::post(self->_strand, [self, output = std::move(output)]() mutable
            {
                self->CompleteDispatch(std::move(output));
            });
        }))
            Close();
        return;
    }

    std::optional<Bytes> output;
    try { output = _handler(frame); }
    catch (...) { }
    CompleteDispatch(std::move(output));
}

void BnetRpcConnection::CompleteDispatch(std::optional<Bytes> output)
{
    OPENSSL_cleanse(_input.data(), _input.size());
    if (_closed || !output)
    {
        if (output && !output->empty())
            OPENSSL_cleanse(output->data(), output->size());
        return Close();
    }
    _output = std::move(*output);
    if (_output.empty())
        return ReadFrame();

    // Validate every outgoing frame before sending any part of a notification+reply batch.
    constexpr std::size_t MaxFrames = 2;
    constexpr std::size_t MaxBatchBytes = MaxFrames * (2 + 65535 + MaxRpcPayloadBytes);
    if (_output.size() > MaxBatchBytes)
        return Close();
    std::span<std::uint8_t const> remaining(_output);
    for (std::size_t frames = 0; !remaining.empty(); ++frames)
    {
        if (frames == MaxFrames)
            return Close();
        auto response = DecodeRpcFrame(remaining);
        if (response.Status != FrameStatus::Complete || !response.Consumed || response.Consumed > remaining.size())
            return Close();
        remaining = remaining.subspan(response.Consumed);
    }
    asio::async_write(_stream, asio::buffer(_output), asio::bind_executor(_strand,
        [self = shared_from_this()](error_code const& error, std::size_t)
        {
            if (error || self->_closed)
                return self->Close();
            OPENSSL_cleanse(self->_output.data(), self->_output.size());
            self->_output.clear();
            self->ReadFrame();
        }));
}

void BnetRpcConnection::Close()
{
    if (_closed)
        return;
    _closed = true;
    _cancelled.store(true);
    error_code ignored;
    _stream.lowest_layer().close(ignored);
    try
    {
        _deadline.cancel();
    }
    catch (boost::system::system_error const&)
    {
        // The underlying socket is already closed; no timer failure may reopen it.
    }
}
}
