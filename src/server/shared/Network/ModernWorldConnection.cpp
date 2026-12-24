/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldConnection.h"
#include "BoundedDispatch.h"
#include <boost/asio/bind_executor.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <openssl/crypto.h>
#include <stdexcept>

namespace Forever::World
{
namespace asio = boost::asio;
using boost::system::error_code;
namespace
{
void Wipe(RecordCipher::Bytes& bytes)
{
    if (!bytes.empty())
        OPENSSL_cleanse(bytes.data(), bytes.size());
    bytes.clear();
}

struct GameplayBuffer
{
    std::optional<RecordCipher::Bytes> Data;
    ~GameplayBuffer()
    {
        if (Data)
            Wipe(*Data);
    }
};
}

ModernWorldConnection::ModernWorldConnection(asio::ip::tcp::socket socket,
    std::unique_ptr<ModernWorldAuthGate> gate, Bnet::BoundedDispatch& worker, Handler handler,
    std::chrono::steady_clock::duration timeout)
    : _socket(std::move(socket)), _strand(asio::make_strand(_socket.get_executor())), _deadline(_strand),
      _gate(std::move(gate)), _worker(worker), _handler(std::move(handler)), _timeout(timeout)
{
    if (!_gate || !_handler || _timeout <= std::chrono::steady_clock::duration::zero())
        throw std::invalid_argument("World connection requires authorized gate, handler and positive timeout");
}

ModernWorldConnection::~ModernWorldConnection()
{
    Wipe(_input);
    Wipe(_output);
}

void ModernWorldConnection::Start()
{
    asio::dispatch(_strand, [self = shared_from_this()]
    {
        if (self->_started || self->_closed)
            return;
        self->_started = true;
        auto greeting = GreetingText(Direction::ServerToClient);
        self->Write(Bytes(greeting.begin(), greeting.end()), AfterWrite::Greeting);
    });
}

void ModernWorldConnection::Stop()
{
    asio::dispatch(_strand, [self = shared_from_this()] { self->Close(); });
}

void ModernWorldConnection::ArmDeadline()
{
    _deadline.expires_after(_timeout);
    _deadline.async_wait([self = shared_from_this()](error_code const& error)
    {
        if (!error)
            self->Close();
    });
}

void ModernWorldConnection::Write(Bytes output, AfterWrite next)
{
    if (_closed || output.empty())
    {
        Wipe(output);
        return Close();
    }
    _output = std::move(output);
    ArmDeadline();
    asio::async_write(_socket, asio::buffer(_output), asio::bind_executor(_strand,
        [self = shared_from_this(), next](error_code const& error, std::size_t)
        {
            Wipe(self->_output);
            if (error || self->_closed)
                return self->Close();
            if (next == AfterWrite::Greeting)
                self->ReadGreeting();
            else
                self->ReadFrame();
        }));
}

void ModernWorldConnection::ReadGreeting()
{
    _input.resize(GreetingText(Direction::ClientToServer).size());
    ArmDeadline();
    asio::async_read(_socket, asio::buffer(_input), asio::bind_executor(_strand,
        [self = shared_from_this()](error_code const& error, std::size_t)
        {
            if (error || self->_closed)
                return self->Close();
            auto reply = self->_gate->AcceptGreeting(self->_input);
            Wipe(self->_input);
            if (!reply)
                return self->Close();
            self->Write(std::move(*reply));
        }));
}

void ModernWorldConnection::ReadFrame()
{
    _input.resize(HeaderBytes);
    ArmDeadline();
    asio::async_read(_socket, asio::buffer(_input), asio::bind_executor(_strand,
        [self = shared_from_this()](error_code const& error, std::size_t)
        {
            if (error || self->_closed)
                return self->Close();
            auto protection = self->_gate->GetState() == ModernWorldAuthGate::State::Encrypted
                ? Protection::Encrypted : Protection::Plaintext;
            auto header = DecodeFrame(self->_input, protection);
            if (header.Status != DecodeStatus::Incomplete || header.RequiredBytes < HeaderBytes + OpcodeBytes ||
                header.RequiredBytes >= HeaderBytes + NormalPayloadLimit)
                return self->Close();
            self->_input.resize(header.RequiredBytes);
            // Keep the same deadline across header and payload reads.
            asio::async_read(self->_socket, asio::buffer(self->_input.data() + HeaderBytes,
                self->_input.size() - HeaderBytes), asio::bind_executor(self->_strand,
                    [self](error_code const& bodyError, std::size_t)
                    {
                        if (bodyError || self->_closed)
                            return self->Close();
                        self->DispatchFrame();
                    }));
        }));
}

void ModernWorldConnection::DispatchFrame()
{
    auto state = _gate->GetState();
    if (state == ModernWorldAuthGate::State::AwaitSession)
    {
        _authInFlight = true;
        ArmDeadline();
        if (!_worker.TryPost([self = shared_from_this()]
        {
            std::optional<Bytes> reply;
            try
            {
                if (!self->_cancelled.load())
                    reply = self->_gate->AcceptPlainFrame(self->_input);
            }
            catch (...) { }
            asio::post(self->_strand, [self, reply = std::move(reply)]() mutable
            {
                self->CompleteAuth(std::move(reply));
            });
        }))
        {
            _authInFlight = false;
            Close();
        }
        return;
    }
    if (state == ModernWorldAuthGate::State::AwaitAck)
    {
        auto reply = _gate->AcceptPlainFrame(_input);
        Wipe(_input);
        if (!reply || !reply->empty())
            return Close();
        return ReadFrame();
    }
    if (state != ModernWorldAuthGate::State::Encrypted)
        return Close();

    auto plaintext = _gate->Open(_input);
    Wipe(_input);
    if (!plaintext)
        return Close();
    auto identity = _gate->GetIdentity();
    if (!identity)
    {
        Wipe(*plaintext);
        return Close();
    }
    std::shared_ptr<GameplayBuffer> buffer;
    try
    {
        buffer = std::make_shared<GameplayBuffer>();
        buffer->Data = std::move(plaintext);
    }
    catch (...)
    {
        if (plaintext)
            Wipe(*plaintext);
        return Close();
    }

    // Only the worker owns and reads the authenticated payload while dispatch is pending.
    // A closed connection may outlive a bounded read job, but it cannot send that job's reply.
    ArmDeadline();
    if (!_worker.TryPost([self = shared_from_this(), scope = *identity, buffer]
    {
        std::optional<Bytes> response;
        try
        {
            if (!self->_cancelled.load())
                response = self->_handler(scope, *buffer->Data);
        }
        catch (...) { }
        Wipe(*buffer->Data);
        buffer->Data = std::move(response);
        asio::post(self->_strand, [self, buffer]
        {
            self->CompleteGameplay(std::move(buffer->Data));
        });
    }))
        Close();
}

void ModernWorldConnection::CompleteGameplay(std::optional<Bytes> response)
{
    if (_closed || std::chrono::steady_clock::now() >= _deadline.expiry() || !response)
    {
        if (response)
            Wipe(*response);
        return Close();
    }
    if (response->empty())
        return ReadFrame();

    auto encrypted = _gate->Seal(*response);
    Wipe(*response);
    if (!encrypted)
        return Close();

    Write(std::move(*encrypted));
}

void ModernWorldConnection::CompleteAuth(std::optional<Bytes> reply)
{
    _authInFlight = false;
    Wipe(_input);
    if (_closed || !reply || reply->empty())
    {
        if (reply)
            Wipe(*reply);
        _gate->Close();
        return Close();
    }
    Write(std::move(*reply));
}

void ModernWorldConnection::Close()
{
    if (_closed)
        return;
    _closed = true;
    _cancelled.store(true);
    error_code ignored;
    _socket.close(ignored);
    try { _deadline.cancel(); }
    catch (boost::system::system_error const&) { }
    if (!_authInFlight)
        _gate->Close();
    // Outstanding socket operations and worker jobs retain self. They finish before buffer destruction.
}
}
