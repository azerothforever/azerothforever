/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BnetRpcConnection.h"
#include "ConnectService.h"
#include "test_bnet_wire.h"
#include <boost/asio/io_context.hpp>
#include <boost/asio/ssl.hpp>
#include <array>
#include <iostream>
#include <memory>
#include <thread>

using namespace Forever::Bnet;
using namespace TestWire;
namespace asio = boost::asio;
namespace ssl = asio::ssl;
using asio::ip::tcp;
using Stream = ssl::stream<tcp::socket>;

struct TestServer
{
    asio::io_context Io;
    ssl::context Context{ ssl::context::tls_server };
    tcp::acceptor Acceptor{ Io, tcp::endpoint(asio::ip::address_v4::loopback(), 0) };
    tcp::endpoint Endpoint = Acceptor.local_endpoint();
    std::jthread Thread;

    TestServer(char const* certificate, char const* key)
    {
        ConfigureServerTls(Context, certificate, key);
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
            auto service = std::make_shared<ConnectService>(TransportId{ 1, 2 }, TransportId{ 3, 4 });
            auto handler = [service](RpcFrame const& frame) -> std::optional<Bytes>
            {
                auto reply = service->Handle(frame, 1700000000123ULL);
                if (reply.empty())
                    return {};
                return reply;
            };
            std::make_shared<BnetRpcConnection>(std::move(socket), Context, handler, std::chrono::seconds(3))->Start();
            Accept();
        });
    }
};

int main(int argc, char** argv)
{
    if (argc != 3)
        return 2;
    try
    {
        TestServer server(argv[1], argv[2]);
        asio::io_context io;
        ssl::context trusted(ssl::context::tls_client);
        trusted.load_verify_file(argv[1]);
        trusted.set_verify_mode(ssl::verify_peer);
        Stream client(io, trusted);
        client.set_verify_callback(ssl::host_name_verification("localhost"));
        client.next_layer().connect(server.Endpoint);
        client.handshake(ssl::stream_base::client);
        Check(SSL_version(client.native_handle()) >= TLS1_2_VERSION, "unsupported Connect TLS version");

        wire::ConnectRequest connect;
        connect.mutable_client_id()->set_label(5);
        connect.mutable_client_id()->set_epoch(6);
        auto request = Request(ConnectionServiceHash, ConnectMethod, 42, connect.SerializeAsString());
        Send(client, request);
        auto bytes = Read(client);
        auto header = Header(bytes);
        auto response = Payload<wire::ConnectResponse>(bytes);
        Check(header.service_id() == 0xFE && header.token() == 42 && header.ciid() == response.ciid() &&
            response.server_id().label() == 1 && response.client_id().label() == 5 &&
            response.use_bindless_rpc() && response.server_time() == 1700000000123ULL, "native TLS Connect differs");
        Send(client, Request(ConnectionServiceHash, KeepAliveMethod, 43));
        header = Header(Read(client));
        Check(header.token() == 43 && header.status() == 0 && header.ciid() == response.ciid(), "TLS KeepAlive differs");
        Send(client, request);
        std::array<Byte, 1> buffer{};
        boost::system::error_code error;
        auto count = client.read_some(asio::buffer(buffer), error);
        Check(bool(error) && !count, "duplicate TLS Connect accepted");
        std::cout << "Typed native protobuf Connect over TLS and KeepAlive verified\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
