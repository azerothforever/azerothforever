/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BnetRpcConnection.h"
#include "LoginHttpsConnection.h"
#include "test_login_http_helpers.h"
#include <boost/asio/io_context.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/write.hpp>
#include <array>
#include <iostream>
#include <thread>

using namespace TestLoginHttp;
namespace asio = boost::asio;
namespace ssl = asio::ssl;
namespace beast = boost::beast;
using asio::ip::tcp;
using Stream = ssl::stream<tcp::socket>;

struct TestServer
{
    static constexpr std::string_view Password = "SyntheticHttpsOnly-NotARealAccount";
    asio::io_context Io;
    ssl::context Context{ ssl::context::tls_server };
    tcp::acceptor Acceptor{ Io, tcp::endpoint(asio::ip::address_v4::loopback(), 0) };
    tcp::endpoint Endpoint = Acceptor.local_endpoint();
    LocalAccount Account{ 77, "ALPHA@LOCAL", Srp2::Register(Srp2::UsernameDigest("ALPHA@LOCAL"), Password), true };
    LocalLoginService Login{
        [this](std::string_view login) -> std::optional<LocalAccount>
            { return login == Account.Login ? std::optional<LocalAccount>(Account) : std::nullopt; },
        [this](std::uint64_t id) { return Account.Id == id && Account.Enabled; } };
    LocalLoginHttp Router{ Login, "https://localhost:" + std::to_string(Endpoint.port()),
        [this](std::uint64_t id)
        {
            Check(id == Account.Id, "unauthorized HTTPS game account lookup");
            return std::vector<LocalGameAccount>{{ "SyntheticHttpsWoW1", 0 }};
        } };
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
            std::make_shared<LoginHttpsConnection>(std::move(socket), Context, Router, std::chrono::seconds(3))->Start();
            Accept();
        });
    }
};

Response Send(Stream& stream, beast::flat_buffer& buffer, Request const& request)
{
    http::write(stream, request);
    Response result;
    http::read(stream, buffer, result);
    return result;
}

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
        Check(SSL_version(client.native_handle()) >= TLS1_2_VERSION, "unsupported HTTPS TLS version");
        beast::flat_buffer buffer;
        auto form = ReadJson(Send(client, buffer, Get(LoginPath)));
        Check(String(form, "srp_url") == "https://localhost:" + std::to_string(server.Endpoint.port()) +
            "/bnetserver/login/srp/", "dynamic HTTPS origin differs");
        auto challenge = ReadChallenge(Send(client, buffer, Post(SrpPath, Form("alpha"))));
        auto proof = TestSrp2::Prove(challenge, TestServer::Password);
        auto proofRequest = ProofRequest(challenge, "alpha", proof);
        auto ticket = ReadTicket(Send(client, buffer, proofRequest), proof.M2);
        auto list = ReadJson(Send(client, buffer, GameAccounts(ticket))).at("game_accounts").as_array();
        Check(list.size() == 1 && String(list[0].as_object(), "display_name") == "SyntheticHttpsWoW1",
            "HTTPS authorized game account list differs");
        Check(!ReadJson(Send(client, buffer, proofRequest)).contains("login_ticket"), "HTTPS proof replay accepted");
        Check(server.Login.ConsumeTicket(ticket, LoginTicketStore::Clock::now()) == 77 &&
            Send(client, buffer, GameAccounts(ticket)).result() == http::status::unauthorized,
            "consumed HTTPS ticket still authorized");
        challenge = ReadChallenge(Send(client, buffer, Post(SrpPath, Form("alpha"))));
        auto wrong = TestSrp2::Prove(challenge, "SyntheticWrongOnly");
        Check(!ReadJson(Send(client, buffer, ProofRequest(challenge, "alpha", wrong))).contains("login_ticket"),
            "wrong HTTPS proof accepted");

        // Parser rejects oversized request before routing.
        auto oversized = Post(SrpPath, Form("alpha"));
        oversized.body().assign(LocalLoginHttp::BodyLimit + 1, 'x');
        oversized.prepare_payload();
        boost::system::error_code error;
        http::write(client, oversized, error);
        Response response;
        if (!error)
            http::read(client, buffer, response, error);
        Check(bool(error), "oversized HTTPS request did not close");

        ssl::context untrusted(ssl::context::tls_client);
        untrusted.set_verify_mode(ssl::verify_peer);
        Stream rejected(io, untrusted);
        rejected.set_verify_callback(ssl::host_name_verification("localhost"));
        rejected.next_layer().connect(server.Endpoint);
        rejected.handshake(ssl::stream_base::client, error);
        Check(bool(error), "untrusted HTTPS certificate accepted");
        Stream wrongHost(io, trusted);
        wrongHost.set_verify_callback(ssl::host_name_verification("example.invalid"));
        wrongHost.next_layer().connect(server.Endpoint);
        wrongHost.handshake(ssl::stream_base::client, error);
        Check(bool(error), "mismatched HTTPS certificate hostname accepted");
        Stream partial(io, trusted);
        partial.set_verify_callback(ssl::host_name_verification("localhost"));
        partial.next_layer().connect(server.Endpoint);
        partial.handshake(ssl::stream_base::client);
        std::string incomplete = "GET /bnetserver/login/ HTTP/1.1\r\n";
        asio::write(partial, asio::buffer(incomplete));
        std::array<char, 64> partialBytes{};
        auto partialCount = partial.read_some(asio::buffer(partialBytes), error);
        Check(bool(error) && !partialCount, "incomplete HTTPS request did not time out");

        tcp::socket plaintext(io);
        plaintext.connect(server.Endpoint);
        std::string request = "GET /bnetserver/login/ HTTP/1.1\r\nHost: localhost\r\n\r\n";
        asio::write(plaintext, asio::buffer(request), error);
        std::array<char, 64> bytes{};
        std::size_t count = plaintext.read_some(asio::buffer(bytes), error);
        Check(bool(error) || !std::string_view(bytes.data(), count).starts_with("HTTP/"), "plaintext HTTP accepted");

        tcp::socket silent(io);
        silent.connect(server.Endpoint);
        count = silent.read_some(asio::buffer(bytes), error);
        Check(bool(error) && !count, "silent TLS handshake did not time out");
        std::cout << "HTTPS login loopback: authenticated TLS, dynamic SRP, ticket and failure paths passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
