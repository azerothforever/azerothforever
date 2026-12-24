/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BnetRpcConnection.h"
#include <boost/asio/io_context.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <array>
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace asio = boost::asio;
namespace ssl = asio::ssl;
using asio::ip::tcp;
using Forever::Bnet::BnetRpcConnection;
using Forever::Bnet::DecodeRpcFrame;
using Forever::Bnet::FrameStatus;
using Forever::Bnet::RpcFrame;
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using Stream = ssl::stream<tcp::socket>;

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct TestServer
{
    asio::io_context Io;
    ssl::context Context{ ssl::context::tls_server };
    tcp::acceptor Acceptor{ Io, tcp::endpoint(asio::ip::address_v4::loopback(), 0) };
    tcp::endpoint Endpoint = Acceptor.local_endpoint();
    std::atomic<unsigned> Dispatched{ 0 };
    std::jthread Thread;

    TestServer(char const* certificate, char const* key)
    {
        Forever::Bnet::ConfigureServerTls(Context, certificate, key);
        Accept();
        Thread = std::jthread([this] { Io.run(); });
    }
    ~TestServer() { Io.stop(); }

    void Accept()
    {
        Acceptor.async_accept([this](boost::system::error_code const& error, tcp::socket socket)
        {
            if (error)
                return;
            auto handler = [this](RpcFrame const& frame) -> Bytes
            {
                if (frame.Header.ServiceId || frame.Header.MethodId != 1 || frame.Header.Token > 127)
                    return {};
                ++Dispatched;
                // Synthetic test-only response; not a Connect or authentication service.
                return { 0, 7, 0x08, 0xFE, 1, 0x18, Byte(frame.Header.Token), 0x30, 0 };
            };
            std::make_shared<BnetRpcConnection>(std::move(socket), Context, handler, std::chrono::seconds(3))->Start();
            Accept();
        });
    }
};

void ExpectResponse(Stream& stream, Byte token)
{
    std::array<Byte, 9> bytes{};
    asio::read(stream, asio::buffer(bytes));
    auto frame = DecodeRpcFrame(bytes);
    Check(frame.Status == FrameStatus::Complete && frame.Header.ServiceId == 0xFE && frame.Header.Status == 0 &&
        frame.Header.Token == token && !frame.Header.PayloadSize, "TLS RPC response differs");
}

void ExpectClosed(tcp::socket& socket)
{
    std::array<Byte, 1> bytes{};
    boost::system::error_code error;
    auto count = socket.read_some(asio::buffer(bytes), error);
    Check(bool(error) && !count, "unauthenticated socket did not close");
}

int main(int argc, char** argv)
{
    if (argc != 3)
        return 2;
    try
    {
        TestServer server(argv[1], argv[2]);
        auto endpoint = server.Endpoint;
        asio::io_context clientIo;
        ssl::context trusted(ssl::context::tls_client);
        trusted.load_verify_file(argv[1]);
        trusted.set_verify_mode(ssl::verify_peer);
        Stream client(clientIo, trusted);
        client.set_verify_callback(ssl::host_name_verification("localhost"));
        client.next_layer().connect(endpoint);
        client.handshake(ssl::stream_base::client);
        Check(SSL_version(client.native_handle()) >= TLS1_2_VERSION, "negotiated unsupported TLS version");
        std::array<Byte, 8> request{ 0, 6, 0x08, 0, 0x10, 1, 0x18, 7 };
        asio::write(client, asio::buffer(request.data(), 1));
        asio::write(client, asio::buffer(request.data() + 1, request.size() - 1));
        ExpectResponse(client, 7);
        request.back() = 8;
        Bytes joined(request.begin(), request.end());
        request.back() = 9;
        joined.insert(joined.end(), request.begin(), request.end());
        asio::write(client, asio::buffer(joined));
        ExpectResponse(client, 8);
        ExpectResponse(client, 9);
        std::array<Byte, 2> invalid{ 0, 0 };
        asio::write(client, asio::buffer(invalid));
        boost::system::error_code error;
        auto count = client.read_some(asio::buffer(invalid), error);
        Check(bool(error) && !count, "malformed RPC frame did not close TLS connection");

        ssl::context untrusted(ssl::context::tls_client);
        untrusted.set_verify_mode(ssl::verify_peer);
        Stream rejected(clientIo, untrusted);
        rejected.set_verify_callback(ssl::host_name_verification("localhost"));
        rejected.next_layer().connect(endpoint);
        rejected.handshake(ssl::stream_base::client, error);
        Check(bool(error), "untrusted test certificate was accepted");
        Stream wrongHost(clientIo, trusted);
        wrongHost.set_verify_callback(ssl::host_name_verification("example.invalid"));
        wrongHost.next_layer().connect(endpoint);
        wrongHost.handshake(ssl::stream_base::client, error);
        Check(bool(error), "mismatched certificate hostname was accepted");
        // Partial RPC frame after valid TLS must time out as a whole (not per fragment).
        Stream partial(clientIo, trusted);
        partial.set_verify_callback(ssl::host_name_verification("localhost"));
        partial.next_layer().connect(endpoint);
        partial.handshake(ssl::stream_base::client);
        asio::write(partial, asio::buffer(request.data(), 1));
        count = partial.read_some(asio::buffer(invalid), error);
        Check(bool(error) && !count, "incomplete RPC frame did not time out");
        // Connect without issuing a TLS handshake. The fixed deadline must close the socket.
        tcp::socket silent(clientIo);
        silent.connect(endpoint);
        ExpectClosed(silent);
        Check(server.Dispatched == 3, "invalid, untrusted or silent connections reached dispatcher");
        std::cout << "TLS loopback: peer trust, fragmentation, coalescing, malformed input and both deadlines passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
