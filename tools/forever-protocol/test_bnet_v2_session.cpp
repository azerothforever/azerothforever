/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BnetRpcConnection.h"
#include "BoundedDispatch.h"
#include "LoginHttpsConnection.h"
#include "ModernBnetSession.h"
#include "bnet_auth_v2.pb.h"
#include "test_bnet_wire.h"
#include "test_modern_realm_helpers.h"
#include "test_login_http_helpers.h"
#include <boost/asio/io_context.hpp>
#include <boost/asio/ssl.hpp>
#include <atomic>
#include <iostream>
#include <future>
#include <thread>

using namespace Forever::Bnet;
namespace tw = TestWire;
namespace th = TestLoginHttp;
namespace wire = ::forever::bnet::wire;
namespace asio = boost::asio;
namespace ssl = asio::ssl;
namespace beast = boost::beast;
namespace http = beast::http;
using asio::ip::tcp;
using Stream = ssl::stream<tcp::socket>;
using namespace std::chrono_literals;

struct Server
{
    static constexpr std::string_view Password = "SyntheticBnetSessionOnly-NotReal";
    asio::io_context Io;
    ssl::context Context{ ssl::context::tls_server };
    tcp::acceptor BnetAcceptor{ Io, tcp::endpoint(asio::ip::address_v4::loopback(), 0) };
    tcp::acceptor HttpAcceptor{ Io, tcp::endpoint(asio::ip::address_v4::loopback(), 0) };
    tcp::endpoint BnetEndpoint = BnetAcceptor.local_endpoint();
    tcp::endpoint HttpEndpoint = HttpAcceptor.local_endpoint();
    std::string Origin = "https://localhost:" + std::to_string(HttpEndpoint.port());
    std::atomic<unsigned> Lookups{ 0 };
    LocalAccount Account{ 77, "ALPHA@LOCAL", Srp2::Register(Srp2::UsernameDigest("ALPHA@LOCAL"), Password), true };
    LocalLoginService Login{
        [this](std::string_view login) -> std::optional<LocalAccount>
            { ++Lookups; return login == Account.Login ? std::optional<LocalAccount>(Account) : std::nullopt; },
        [this](std::uint64_t id) { return id == Account.Id && Account.Enabled; } };
    LocalLoginHttp Router{ Login, Origin, [this](std::uint64_t id)
        {
            tw::Check(id == Account.Id, "unauthorized HTTPS account list lookup");
            return std::vector<LocalGameAccount>{{ "SyntheticWoW1", 0 }};
        } };
    std::atomic<unsigned> Authenticated{ 0 };
    std::atomic<unsigned> HandledBnet{ 0 };
    std::chrono::steady_clock::duration BnetTimeout;
    std::chrono::steady_clock::duration HttpTimeout;
    std::uint32_t NextSession = 100;
    BoundedDispatch Workers{ 2, 16 };
    std::jthread Thread;

    Server(char const* certificate, char const* key, std::chrono::steady_clock::duration bnetTimeout = 15s,
        std::chrono::steady_clock::duration httpTimeout = 5s) : BnetTimeout(bnetTimeout), HttpTimeout(httpTimeout)
    {
        ConfigureServerTls(Context, certificate, key);
        AcceptBnet();
        AcceptHttp();
        Thread = std::jthread([this] { Io.run(); });
    }
    ~Server()
    {
        Workers.StopAccepting();
        Io.stop();
        if (Thread.joinable()) Thread.join();
        Workers.Join();
    }

    void AcceptBnet()
    {
        BnetAcceptor.async_accept([this](boost::system::error_code const& error, tcp::socket socket)
        {
            if (error)
                return;
            auto session = std::make_shared<ModernBnetSession>(TransportId{ 1, 2 }, TransportId{ NextSession++, 2 },
                Login, Origin + "/bnetserver/login/", [this](std::uint64_t id)
                {
                    tw::Check(id == Account.Id, "unauthorized BNet game account map");
                    return std::vector<AuthorizedGameAccount>{{ 9901, 2 }};
                }, TestRealm::Catalog());
            auto handler = [this, session](RpcFrame const& request)
            {
                ++HandledBnet;
                auto before = session->AuthenticatedAccount();
                auto wall = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
                auto reply = session->Handle(request, LoginTicketStore::Clock::now(), static_cast<std::uint64_t>(wall));
                if (!before && session->AuthenticatedAccount())
                {
                    tw::Check(session->AuthenticatedAccount() == Account.Id, "unexpected authenticated local account");
                    ++Authenticated;
                }
                return reply;
            };
            std::make_shared<BnetRpcConnection>(std::move(socket), Context, handler, BnetTimeout, &Workers)->Start();
            AcceptBnet();
        });
    }

    void AcceptHttp()
    {
        HttpAcceptor.async_accept([this](boost::system::error_code const& error, tcp::socket socket)
        {
            if (error)
                return;
            std::make_shared<LoginHttpsConnection>(std::move(socket), Context, Router, HttpTimeout, &Workers)->Start();
            AcceptHttp();
        });
    }
};

void ConnectTls(Stream& client, tcp::endpoint endpoint)
{
    client.set_verify_callback(ssl::host_name_verification("localhost"));
    client.next_layer().connect(endpoint);
    client.handshake(ssl::stream_base::client);
}

std::string ConnectBnet(Stream& client)
{
    wire::ConnectRequest request;
    request.set_use_bindless_rpc(true);
    tw::Send(client, tw::Request(ConnectionServiceHash, ConnectMethod, 10, request.SerializeAsString()));
    auto bytes = tw::Read(client);
    auto header = tw::Header(bytes);
    auto response = tw::Payload<wire::ConnectResponse>(bytes);
    tw::Check(header.service_id() == 0xFE && header.token() == 10 && response.use_bindless_rpc() &&
        response.server_id().label() == 1 && header.ciid() == response.ciid(), "modern TLS Connect failed");
    return response.ciid();
}

wire::AuthLogonRequest Logon(std::uint32_t build = 71619, std::string const& cached = {})
{
    wire::AuthLogonRequest request;
    request.set_title_id(WoWTitleId);
    request.set_platform("Wn64");
    request.set_locale("zhCN");
    request.set_application_version(build);
    if (!cached.empty())
        request.mutable_logon_options()->set_auth_token(cached);
    return request;
}

void SendLogon(Stream& client, std::uint32_t token, wire::AuthLogonRequest const& logon)
{
    tw::Send(client, tw::Request(AuthenticationServiceV2Hash, 1, token, logon.SerializeAsString()));
}

void ExpectStatus(Stream& client, std::uint32_t token, std::uint32_t status)
{
    auto header = tw::Header(tw::Read(client));
    tw::Check(header.service_id() == 0xFE && header.token() == token && header.has_status() &&
        header.status() == status && !header.size(), "unexpected BNet status");
}

void ExpectChallenge(Stream& client, std::uint32_t token, std::string const& origin, std::string const& ciid)
{
    auto bytes = tw::Read(client);
    auto header = tw::Header(bytes);
    auto challenge = tw::Payload<wire::ExternalChallengeNotification>(bytes);
    tw::Check(header.service_id() == 0 && header.service_hash() == AuthenticationListenerV2Hash &&
        header.method_id() == 4 && header.ciid() == ciid && challenge.payload_type() == "web_auth_url" &&
        challenge.payload() == origin + "/bnetserver/login/", "modern web challenge differs");
    ExpectStatus(client, token, 0);
    tw::Send(client, tw::Ack(header.token()));
}

std::string ExpectLogonComplete(Stream& client, std::uint32_t token, std::string const& ciid,
    std::uint64_t account = 77, std::uint64_t game = 9901)
{
    ExpectStatus(client, token, 0);
    auto bytes = tw::Read(client);
    auto header = tw::Header(bytes);
    auto notification = tw::Payload<wire::LogonCompleteNotification>(bytes);
    auto const& record = notification.record();
    tw::Check(header.service_id() == 0 && header.service_hash() == AuthenticationListenerV2Hash &&
        header.method_id() == 1 && header.ciid() == ciid && notification.error_code() == 0 &&
        record.account_id() == account && record.game_account_size() == 1 && record.game_account(0).id() == game &&
        record.game_account(0).title_id() == WoWTitleId && record.game_account(0).region() == 2 &&
        record.session_key().size() == 64 && record.session_key().find_first_not_of('\0') != std::string::npos,
        "modern authenticated logon record differs");
    tw::Send(client, tw::Ack(header.token()));
    return record.session_key();
}

void Verify(Stream& client, std::uint32_t token, std::string const& ticket)
{
    wire::VerifyAuthTokenRequest verify;
    verify.set_auth_token(ticket);
    tw::Send(client, tw::Request(AuthenticationServiceV2Hash, 2, token, verify.SerializeAsString()));
}

th::Response HttpSend(Stream& stream, beast::flat_buffer& buffer, th::Request const& request)
{
    http::write(stream, request);
    th::Response response;
    http::read(stream, buffer, response);
    return response;
}

std::string IssueTicket(Stream& stream, beast::flat_buffer& buffer, std::string const& origin,
    std::string_view login = "alpha", std::string_view password = Server::Password,
    std::string_view displayName = "SyntheticWoW1")
{
    auto form = th::ReadJson(HttpSend(stream, buffer, th::Get(th::LoginPath)));
    tw::Check(th::String(form, "srp_url") == origin + "/bnetserver/login/srp/", "web form origin differs");
    auto challenge = th::ReadChallenge(HttpSend(stream, buffer, th::Post(th::SrpPath, th::Form(login))));
    auto proof = TestSrp2::Prove(challenge, password);
    auto ticket = th::ReadTicket(HttpSend(stream, buffer, th::ProofRequest(challenge, login, proof)), proof.M2);
    auto accounts = th::ReadJson(HttpSend(stream, buffer, th::GameAccounts(ticket))).at("game_accounts").as_array();
    tw::Check(accounts.size() == 1 && th::String(accounts[0].as_object(), "display_name") == displayName,
        "authorized HTTPS account mapping differs");
    return ticket;
}

template <typename Request, typename Response>
Response UtilityCall(Stream& client, unsigned method, std::uint32_t token, Request const& request)
{
    tw::Send(client, tw::Request(GameUtilitiesV2Hash, method, token, request.SerializeAsString()));
    auto bytes = tw::Read(client);
    auto header = tw::Header(bytes);
    tw::Check(header.service_id() == 0xFE && header.token() == token && header.has_status() && !header.status(),
        "utility RPC response header");
    return tw::Payload<Response>(bytes);
}

void VerifyDiscovery(Stream& client, std::uint64_t game, bool catalogExpected)
{
    wire::UtilityGetAllValuesRequest all;
    all.set_attribute_key("Command_RealmListRequest_v1");
    auto regions = UtilityCall<wire::UtilityGetAllValuesRequest, wire::UtilityGetAllValuesResponse>(client, 2, 100, all);
    tw::Check(regions.attribute_value_size() == (catalogExpected ? 1 : 0), "realm discovery region count");
    if (catalogExpected)
        tw::Check(regions.attribute_value(0).string_value() == TestRealm::SubRegion, "realm discovery region");
    auto list = TestRealm::Command("Command_RealmListRequest_v1", TestRealm::SubRegion);
    tw::Send(client, tw::Request(GameUtilitiesV2Hash, 1, 101, list.SerializeAsString()));
    ExpectStatus(client, 101, 3);
    tw::Send(client, tw::Request(GameUtilitiesV2Hash, 1, 102, TestRealm::Ticket(game + 1000, 2).SerializeAsString()));
    ExpectStatus(client, 102, 0x8000006E);
    auto ticket = UtilityCall<wire::UtilityProcessTaskRequest, wire::UtilityProcessTaskResponse>(client, 1, 103,
        TestRealm::Ticket(game, 2));
    std::string marker = "AuthRealmListTicket"; marker.push_back('\0');
    tw::Check(ticket.result_size() == 1 && ticket.result(0).name() == "Param_RealmListTicket" &&
        ticket.result(0).value().blob_value() == marker, "realm selection response marker");
    auto result = UtilityCall<wire::UtilityProcessTaskRequest, wire::UtilityProcessTaskResponse>(client, 1, 104, list);
    tw::Check(result.result_size() == 2 && result.result(0).name() == "Param_RealmList" &&
        result.result(1).name() == "Param_CharacterCountList", "realm listing response fields");
    auto realms = TestRealm::Decode(result.result(0).value().blob_value(), "JSONRealmListUpdates:");
    auto const& updates = realms.at("updates").as_array();
    tw::Check(updates.size() == (catalogExpected ? 1 : 0), "unexpected realm data");
    if (catalogExpected)
        tw::Check(updates[0].as_object().at("update").as_object().at("populationState").as_int64() == 0,
            "world realm must be offline");
    auto join = TestRealm::Command("Command_RealmJoinRequest_v1");
    auto* address = join.add_attribute();
    address->set_name("Param_RealmAddress");
    address->mutable_value()->set_uint_value(TestRealm::Address);
    tw::Send(client, tw::Request(GameUtilitiesV2Hash, 1, 105, join.SerializeAsString()));
    ExpectStatus(client, 105, 0x800000E1);
}

// Explicit isolated process fixture: fixed loopback address and only synthetic account credentials.
void VerifyExternal(char const* certificate, unsigned bnetPort, unsigned httpsPort,
    std::uint64_t account, std::uint64_t game, bool catalogExpected)
{
    tw::Check(bnetPort && bnetPort <= 65535 && httpsPort && httpsPort <= 65535 && bnetPort != httpsPort &&
        account && game, "invalid external loopback fixture");
    asio::io_context io;
    ssl::context trusted(ssl::context::tls_client);
    trusted.load_verify_file(certificate);
    trusted.set_verify_mode(ssl::verify_peer);
    auto address = asio::ip::address_v4::loopback();
    tcp::endpoint bnetEndpoint(address, static_cast<unsigned short>(bnetPort));
    tcp::endpoint httpsEndpoint(address, static_cast<unsigned short>(httpsPort));
    auto origin = "https://localhost:" + std::to_string(httpsPort);

    Stream bnet(io, trusted);
    ConnectTls(bnet, bnetEndpoint);
    auto ciid = ConnectBnet(bnet);
    SendLogon(bnet, 20, Logon());
    ExpectChallenge(bnet, 20, origin, ciid);
    Stream web(io, trusted);
    ConnectTls(web, httpsEndpoint);
    beast::flat_buffer buffer;
    auto ticket = IssueTicket(web, buffer, origin, "synthetic", "SyntheticFixtureOnly-DoNotUse", "SyntheticWoW");
    Verify(bnet, 21, ticket);
    (void)ExpectLogonComplete(bnet, 21, ciid, account, game);
    VerifyDiscovery(bnet, game, catalogExpected);
    Verify(bnet, 22, ticket);
    ExpectStatus(bnet, 22, 3);
    tw::Check(HttpSend(web, buffer, th::GameAccounts(ticket)).result() == http::status::unauthorized,
        "persistent ticket reused after logon");

    Stream replay(io, trusted);
    ConnectTls(replay, bnetEndpoint);
    auto replayCiid = ConnectBnet(replay);
    SendLogon(replay, 30, Logon(71619, ticket));
    ExpectChallenge(replay, 30, origin, replayCiid);
    Verify(replay, 31, ticket);
    ExpectStatus(replay, 31, 3);
    std::cout << "Standalone bnetserver real TLS/HTTPS persistent synthetic login and replay checks passed\n";
}

int main(int argc, char** argv)
{
    if (argc != 3 && !(argc == 8 && std::string_view(argv[1]) == "--external"))
        return 2;
    try
    {
        if (argc == 8)
        {
            std::string_view mode(argv[7]);
            tw::Check(mode == "empty" || mode == "offline", "invalid realm test mode");
            VerifyExternal(argv[2], std::stoul(argv[3]), std::stoul(argv[4]), std::stoull(argv[5]), std::stoull(argv[6]),
                mode == "offline");
            return 0;
        }
        Server server(argv[1], argv[2]);
        asio::io_context io;
        ssl::context trusted(ssl::context::tls_client);
        trusted.load_verify_file(argv[1]);
        trusted.set_verify_mode(ssl::verify_peer);

        Stream bnet(io, trusted);
        ConnectTls(bnet, server.BnetEndpoint);
        auto ciid = ConnectBnet(bnet);
        wire::UtilityGetAllValuesRequest preauth;
        preauth.set_attribute_key("Command_RealmListRequest_v1");
        tw::Send(bnet, tw::Request(GameUtilitiesV2Hash, 2, 90, preauth.SerializeAsString()));
        ExpectStatus(bnet, 90, 3);
        SendLogon(bnet, 20, Logon());
        ExpectChallenge(bnet, 20, server.Origin, ciid);
        Stream web(io, trusted);
        ConnectTls(web, server.HttpEndpoint);
        beast::flat_buffer buffer;
        auto ticket = IssueTicket(web, buffer, server.Origin);
        Verify(bnet, 21, ticket);
        auto key = ExpectLogonComplete(bnet, 21, ciid);
        VerifyDiscovery(bnet, 9901, true);
        Verify(bnet, 22, ticket);
        ExpectStatus(bnet, 22, 3);
        tw::Check(HttpSend(web, buffer, th::GameAccounts(ticket)).result() == http::status::unauthorized,
            "BNet-authenticated ticket not consumed");
        tw::Send(bnet, tw::Request(ConnectionServiceHash, KeepAliveMethod, 23));
        ExpectStatus(bnet, 23, 0);

        Stream wrongBuild(io, trusted);
        ConnectTls(wrongBuild, server.BnetEndpoint);
        ConnectBnet(wrongBuild);
        SendLogon(wrongBuild, 30, Logon(71542));
        ExpectStatus(wrongBuild, 30, 0x1C);
        auto bad = Logon();
        bad.set_title_id(123);
        SendLogon(wrongBuild, 31, bad);
        ExpectStatus(wrongBuild, 31, 0x4D);
        bad = Logon();
        bad.set_platform("wrong");
        SendLogon(wrongBuild, 32, bad);
        ExpectStatus(wrongBuild, 32, 0x4F);
        bad = Logon();
        bad.set_locale("enUS");
        SendLogon(wrongBuild, 33, bad);
        ExpectStatus(wrongBuild, 33, 0x4E);
        Verify(wrongBuild, 34, ticket);
        ExpectStatus(wrongBuild, 34, 3);

        Stream cached(io, trusted);
        ConnectTls(cached, server.BnetEndpoint);
        auto cachedCiid = ConnectBnet(cached);
        auto second = IssueTicket(web, buffer, server.Origin);
        SendLogon(cached, 40, Logon(71619, second));
        auto secondKey = ExpectLogonComplete(cached, 40, cachedCiid);
        tw::Check(key != secondKey, "session key reused");

        Stream replay(io, trusted);
        ConnectTls(replay, server.BnetEndpoint);
        auto replayCiid = ConnectBnet(replay);
        SendLogon(replay, 50, Logon(71619, second));
        ExpectChallenge(replay, 50, server.Origin, replayCiid);
        Verify(replay, 51, second);
        ExpectStatus(replay, 51, 3);
        tw::Check(server.Authenticated == 2, "invalid/replay BNet state authenticated");

        Stream unconnected(io, trusted);
        ConnectTls(unconnected, server.BnetEndpoint);
        SendLogon(unconnected, 60, Logon());
        std::array<tw::Byte, 1> byte{};
        boost::system::error_code error;
        auto count = unconnected.read_some(asio::buffer(byte), error);
        tw::Check(bool(error) && !count, "Logon before Connect accepted");
        // The queue includes running jobs. A full queue must close both real TLS transports.
        {
            Server packed(argv[1], argv[2], 2s, 2s);
            std::promise<void> unlock;
            auto gate = unlock.get_future().share();
            unsigned jobs = 0;
            while (jobs < 16 && packed.Workers.TryPost([gate] { gate.wait(); }))
                ++jobs;
            tw::Check(jobs == 16, "unable to saturate worker pool");
            auto handled = packed.HandledBnet.load();
            auto lookedUp = packed.Lookups.load();
            Stream overloaded(io, trusted);
            ConnectTls(overloaded, packed.BnetEndpoint);
            wire::ConnectRequest request;
            request.set_use_bindless_rpc(true);
            tw::Send(overloaded, tw::Request(ConnectionServiceHash, ConnectMethod, 70, request.SerializeAsString()));
            error.clear();
            tw::Check(!overloaded.read_some(asio::buffer(byte), error) && bool(error), "BNet overload not closed");
            Stream overloadedHttp(io, trusted);
            ConnectTls(overloadedHttp, packed.HttpEndpoint);
            http::write(overloadedHttp, th::Post(th::SrpPath, th::Form("alpha")));
            beast::flat_buffer overloadBuffer;
            th::Response overloadResponse;
            error.clear();
            http::read(overloadedHttp, overloadBuffer, overloadResponse, error);
            tw::Check(bool(error), "HTTPS overload not closed");
            unlock.set_value();
            tw::Check(packed.HandledBnet == handled && packed.Lookups == lookedUp, "overload executed handler");
        }
        // Two blocked workers force pending BNet and HTTPS requests to time out while queued.
        // After release the cancelled requests must never reach handlers.
        {
            Server slow(argv[1], argv[2], 500ms, 500ms);
            std::promise<void> unlock;
            auto gate = unlock.get_future().share();
            tw::Check(slow.Workers.TryPost([gate] { gate.wait(); }) &&
                slow.Workers.TryPost([gate] { gate.wait(); }), "unable to occupy workers");
            Stream waitingBnet(io, trusted);
            ConnectTls(waitingBnet, slow.BnetEndpoint);
            wire::ConnectRequest request;
            request.set_use_bindless_rpc(true);
            tw::Send(waitingBnet, tw::Request(ConnectionServiceHash, ConnectMethod, 80, request.SerializeAsString()));
            error.clear();
            tw::Check(!waitingBnet.read_some(asio::buffer(byte), error) && bool(error), "queued BNet timeout");
            Stream waitingHttp(io, trusted);
            ConnectTls(waitingHttp, slow.HttpEndpoint);
            http::write(waitingHttp, th::Post(th::SrpPath, th::Form("alpha")));
            beast::flat_buffer timeoutBuffer;
            th::Response timeoutResponse;
            error.clear();
            http::read(waitingHttp, timeoutBuffer, timeoutResponse, error);
            tw::Check(bool(error), "queued HTTPS timeout");
            unlock.set_value();
            slow.Workers.Join();
            tw::Check(!slow.HandledBnet.load() && !slow.Lookups.load(), "cancelled authentication job ran");
        }
        std::cout << "BNet v2 TLS + HTTPS local SRP login: Connect, exact build, challenge, ticket, LogonComplete, rejections passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
