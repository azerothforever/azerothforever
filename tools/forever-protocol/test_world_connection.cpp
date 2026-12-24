/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * Actual local TCP test; runtime synthetic proof/key/signature only.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernWorldConnection.h"
#include "BoundedDispatch.h"
#include "test_world_synthetic_auth.h"
#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <atomic>
#include <future>
#include <thread>
#ifdef FOREVER_WORLD_GRANT_TEST
#include "ModernAuthRepository.h"
#include "ModernCharacterRosterRepository.h"
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#endif

using namespace Forever::World;
using namespace TestWorld;
using namespace std::chrono_literals;
namespace asio = boost::asio;
using tcp = asio::ip::tcp;

struct Server
{
    asio::io_context Io;
    tcp::acceptor Acceptor{Io, tcp::endpoint(asio::ip::address_v4::loopback(), 0)};
    Forever::Bnet::BoundedDispatch Worker{1, 2};
    ModernWorldAuthGate::Verifier Verify;
    WorldIdentity ExpectedIdentity;
    tcp::endpoint Endpoint = Acceptor.local_endpoint();
    std::chrono::steady_clock::duration Timeout;
    std::atomic<unsigned> Verified{0};
    std::atomic<unsigned> Dispatched{0};
    std::function<void()> BeforeVerify;
    ModernWorldConnection::Handler Application;
    std::vector<std::weak_ptr<ModernWorldConnection>> Connections;
    std::jthread Thread;

    explicit Server(SyntheticAuthority& authority, std::chrono::steady_clock::duration timeout = 2s,
        std::function<void()> beforeVerify = {}, ModernWorldConnection::Handler application = {})
        : Server(authority.Callback(), authority.Identity, timeout, std::move(beforeVerify), std::move(application)) { }

    explicit Server(ModernWorldAuthGate::Verifier verify, WorldIdentity identity,
        std::chrono::steady_clock::duration timeout = 2s,
        std::function<void()> beforeVerify = {}, ModernWorldConnection::Handler application = {})
        : Verify(std::move(verify)), ExpectedIdentity(identity), Timeout(timeout), BeforeVerify(std::move(beforeVerify)),
          Application(std::move(application))
    {
        Accept();
        Thread = std::jthread([this] { Io.run(); });
    }

    ~Server()
    {
        Worker.StopAccepting();
        asio::post(Io, [this]
        {
            boost::system::error_code error;
            Acceptor.close(error);
            for (auto const& weak : Connections)
                if (auto connection = weak.lock()) connection->Stop();
        });
        if (Thread.joinable()) Thread.join();
        Worker.Join();
        Io.restart();
        Io.poll();
    }

    void Accept()
    {
        Acceptor.async_accept([this](boost::system::error_code const& error, tcp::socket socket)
        {
            if (error) return;
            auto gate = std::make_unique<ModernWorldAuthGate>(Codes, 0,
                [this](AuthChallenge const& challenge, AuthSessionView const& request)
                {
                    ++Verified;
                    if (BeforeVerify) BeforeVerify();
                    return Verify(challenge, request);
                });
            auto connection = std::make_shared<ModernWorldConnection>(std::move(socket), std::move(gate), Worker,
                [this](WorldIdentity identity, View plaintext) -> std::optional<Bytes>
                {
                    ++Dispatched;
                    if (identity != ExpectedIdentity)
                        return {};
                    if (Application)
                        return Application(identity, plaintext);
                    // Echo only the synthetic authenticated packet.
                    if (plaintext.size() != 5 || plaintext[0] != 1)
                        return {};
                    return Bytes(plaintext.begin(), plaintext.end());
                }, Timeout);
            Connections.emplace_back(connection);
            connection->Start();
            Accept();
        });
    }
};

Bytes ReadFrame(tcp::socket& socket, Protection protection)
{
    Bytes bytes(HeaderBytes);
    asio::read(socket, asio::buffer(bytes));
    auto header = DecodeFrame(bytes, protection);
    Check(header.Status == DecodeStatus::Incomplete && header.RequiredBytes > HeaderBytes &&
        header.RequiredBytes < HeaderBytes + NormalPayloadLimit, "invalid read header");
    bytes.resize(header.RequiredBytes);
    asio::read(socket, asio::buffer(bytes.data() + HeaderBytes, bytes.size() - HeaderBytes));
    auto frame = DecodeFrame(bytes, protection);
    Check(frame.Status == DecodeStatus::Complete && frame.Consumed == bytes.size(), "invalid read record");
    return bytes;
}

void ReadServerGreeting(tcp::socket& client)
{
    auto expected = GreetingText(Direction::ServerToClient);
    Bytes greeting(expected.size());
    asio::read(client, asio::buffer(greeting));
    Check(std::equal(greeting.begin(), greeting.end(), expected.begin()), "incorrect server greeting");
}

AuthChallenge StartClient(tcp::socket& client, tcp::endpoint endpoint)
{
    client.connect(endpoint);
    ReadServerGreeting(client);
    auto greeting = ClientGreeting();
    // Two separate writes. The server reads only the exact required greeting.
    asio::write(client, asio::buffer(greeting.data(), 3));
    asio::write(client, asio::buffer(greeting.data() + 3, greeting.size() - 3));
    auto bytes = ReadFrame(client, Protection::Plaintext);
    auto decoded = DecodeFrame(bytes, Protection::Plaintext);
    Check(decoded.PlaintextOpcode == Codes.Challenge && decoded.Payload.size() == OpcodeBytes + ChallengePayloadBytes,
        "TCP challenge payload");
    AuthChallenge challenge;
    std::copy_n(decoded.Payload.begin() + 4, 32, challenge.DosChallenge.begin());
    std::copy_n(decoded.Payload.begin() + 36, 32, challenge.ServerChallenge.begin());
    challenge.DosZeroBits = decoded.Payload.back();
    return challenge;
}

void SendSession(tcp::socket& client, Bytes const& payload)
{
    auto frame = EncodePlaintextFrame(Codes.Session, payload);
    Check(frame.has_value(), "session frame");
    asio::write(client, asio::buffer(frame->data(), 7));
    asio::write(client, asio::buffer(frame->data() + 7, frame->size() - 7));
}

void ExpectClosed(tcp::socket& client, char const* reason)
{
    std::array<Byte,1> byte{};
    boost::system::error_code error;
    auto count = client.read_some(asio::buffer(byte), error);
    Check(bool(error) && count == 0, reason);
}

void PositiveAndCorrupt(bool tamper)
{
    SyntheticAuthority authority;
    Server server(authority);
    asio::io_context io;
    tcp::socket client(io);
    auto challenge = StartClient(client, server.Endpoint);
    auto payload = SessionPayload(authority, challenge);
    auto transcript = Transcript(challenge, *DecodeAuthSession(payload));
    auto key = Mac(authority.Secret, transcript, 'K');
    auto signedData = Mac(key, transcript, 'S');
    SendSession(client, payload);
    auto reply = ReadFrame(client, Protection::Plaintext);
    auto notice = DecodeFrame(reply, Protection::Plaintext);
    Check(notice.PlaintextOpcode == Codes.EnterEncrypted &&
        VerifySignature(authority.Signer.get(), notice.Payload.subspan(4), signedData), "TCP signature verification");

    RecordCipher sender(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 2);
    RecordCipher receiver(key, Direction::ServerToClient, RecordCipher::Mode::Open, 2);
    Bytes data{1,2,3,4,0xA5};
    auto cipher = sender.Seal(data);
    auto ack = EncodePlaintextFrame(Codes.Ack, {});
    Check(cipher && ack, "ACK and encrypted frame");
    Bytes joined = *ack;
    joined.insert(joined.end(), cipher->begin(), cipher->end());
    // ACK and the first authenticated frame coalesce in one TCP write.
    asio::write(client, asio::buffer(joined));
    auto encrypted = ReadFrame(client, Protection::Encrypted);
    Check(receiver.Open(encrypted) == data && server.Dispatched == 1 && server.Verified == 1,
        "authenticated handler or counters differ");

    auto rejected = tamper ? sender.Seal(data) : cipher;
    Check(rejected.has_value(), "negative record fixture");
    if (tamper) (*rejected)[4] ^= 1; // corrupt GCM tag
    asio::write(client, asio::buffer(*rejected));
    ExpectClosed(client, "tampered or replayed TCP record accepted");
    Check(server.Dispatched == 1, "invalid record reached authenticated handler");
    OPENSSL_cleanse(key.data(), key.size());
}

void NegativePacketAndTimeout()
{
    SyntheticAuthority authority;
    Server server(authority, 500ms);
    asio::io_context io;
    {
        tcp::socket bad(io);
        bad.connect(server.Endpoint);
        ReadServerGreeting(bad);
        Bytes wrong(ClientGreeting().size(), 0xFF);
        asio::write(bad, asio::buffer(wrong));
        ExpectClosed(bad, "wrong TCP greeting accepted");
    }
    {
        tcp::socket oversize(io);
        StartClient(oversize, server.Endpoint);
        Bytes header(16, 0);
        header[2] = 1; // 0x10000 is outside ordinary World length
        asio::write(oversize, asio::buffer(header));
        ExpectClosed(oversize, "oversized frame remained open");
    }
    {
        tcp::socket partial(io);
        StartClient(partial, server.Endpoint);
        Byte one = 10;
        asio::write(partial, asio::buffer(&one, 1));
        ExpectClosed(partial, "partial frame timeout failed");
    }
    {
        tcp::socket earlyAck(io);
        StartClient(earlyAck, server.Endpoint);
        auto ack = EncodePlaintextFrame(Codes.Ack, {});
        asio::write(earlyAck, asio::buffer(*ack));
        ExpectClosed(earlyAck, "ACK before authentication accepted");
        Check(server.Verified == 0, "early ACK reached verifier");
    }
    {
        tcp::socket wrong(io);
        auto challenge = StartClient(wrong, server.Endpoint);
        auto proof = SessionPayload(authority, challenge);
        proof[52] ^= 1;
        SendSession(wrong, proof);
        ExpectClosed(wrong, "invalid TCP proof accepted");
        Check(server.Verified == 1 && server.Dispatched == 0, "invalid auth executed gameplay");
    }
}

void PrematureEncrypted()
{
    SyntheticAuthority authority;
    Server server(authority);
    asio::io_context io;
    tcp::socket client(io);
    auto challenge = StartClient(client, server.Endpoint);
    auto payload = SessionPayload(authority, challenge);
    auto key = Mac(authority.Secret, Transcript(challenge, *DecodeAuthSession(payload)), 'K');
    SendSession(client, payload);
    auto notice = ReadFrame(client, Protection::Plaintext);
    Check(DecodeFrame(notice, Protection::Plaintext).PlaintextOpcode == Codes.EnterEncrypted, "signed notice absent");
    RecordCipher sender(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 2);
    auto encrypted = sender.Seal(Bytes{1,2,3,4,5});
    Check(encrypted.has_value(), "premature encrypted fixture");
    asio::write(client, asio::buffer(*encrypted));
    ExpectClosed(client, "encrypted frame arrived before ACK");
    Check(server.Dispatched == 0, "pre-ACK gameplay accepted");
    OPENSSL_cleanse(key.data(), key.size());
}

void ActiveVerificationTimeout()
{
    SyntheticAuthority authority;
    std::promise<void> entered, release;
    auto started = entered.get_future();
    auto wait = release.get_future().share();
    Server server(authority, 500ms, [&]
    {
        entered.set_value();
        wait.wait_for(5s);
    });
    asio::io_context io;
    tcp::socket client(io);
    auto challenge = StartClient(client, server.Endpoint);
    SendSession(client, SessionPayload(authority, challenge));
    Check(started.wait_for(2s) == std::future_status::ready, "auth worker did not start");
    ExpectClosed(client, "active verification timeout not closed");
    release.set_value();
    server.Worker.Join();
    Check(server.Verified == 1 && server.Dispatched == 0, "timed-out active job delivered gameplay");
}

void Capacity(bool full)
{
    SyntheticAuthority authority;
    Server server(authority, 500ms);
    std::promise<void> release;
    auto gate = release.get_future().share();
    Check(server.Worker.TryPost([gate] { gate.wait(); }), "occupy authentication worker");
    if (full)
        Check(server.Worker.TryPost([gate] { gate.wait(); }), "fill pending auth slot");
    asio::io_context io;
    tcp::socket client(io);
    auto challenge = StartClient(client, server.Endpoint);
    SendSession(client, SessionPayload(authority, challenge));
    ExpectClosed(client, "worker saturation or queued timeout accepted");
    release.set_value();
    server.Worker.Join();
    Check(server.Verified == 0 && server.Dispatched == 0, "cancelled queued world verification executed");
}

void GameplayCapacity(bool full)
{
    SyntheticAuthority authority;
    Server server(authority, 500ms);
    asio::io_context io;
    tcp::socket client(io);
    auto challenge = StartClient(client, server.Endpoint);
    auto payload = SessionPayload(authority, challenge);
    auto key = Mac(authority.Secret, Transcript(challenge, *DecodeAuthSession(payload)), 'K');
    SendSession(client, payload);
    ReadFrame(client, Protection::Plaintext);

    std::promise<void> entered, release;
    auto started = entered.get_future();
    auto wait = release.get_future().share();
    Check(server.Worker.TryPost([&entered, wait] { entered.set_value(); wait.wait_for(5s); }),
        "occupy gameplay worker");
    Check(started.wait_for(2s) == std::future_status::ready, "gameplay worker did not start");
    if (full)
        Check(server.Worker.TryPost([wait] { wait.wait_for(5s); }), "fill gameplay queue");

    auto ack = EncodePlaintextFrame(Codes.Ack, {});
    asio::write(client, asio::buffer(*ack));
    RecordCipher sender(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 2);
    auto encrypted = sender.Seal(Bytes{1, 2, 3, 4, 5});
    Check(encrypted.has_value(), "gameplay capacity fixture");
    asio::write(client, asio::buffer(*encrypted));
    ExpectClosed(client, "gameplay worker capacity or queued timeout not closed");
    release.set_value();
    server.Worker.Join();
    Check(server.Dispatched == 0, "cancelled queued gameplay executed");
    OPENSSL_cleanse(key.data(), key.size());
}

void ActiveGameplayTimeout()
{
    SyntheticAuthority authority;
    std::promise<void> entered, release;
    auto started = entered.get_future();
    auto wait = release.get_future().share();
    Server server(authority, 500ms, {}, [&entered, wait](WorldIdentity, View plaintext) -> std::optional<Bytes>
    {
        entered.set_value();
        wait.wait_for(5s);
        return Bytes(plaintext.begin(), plaintext.end());
    });
    asio::io_context io;
    tcp::socket client(io);
    auto challenge = StartClient(client, server.Endpoint);
    auto payload = SessionPayload(authority, challenge);
    auto key = Mac(authority.Secret, Transcript(challenge, *DecodeAuthSession(payload)), 'K');
    SendSession(client, payload);
    ReadFrame(client, Protection::Plaintext);
    auto ack = EncodePlaintextFrame(Codes.Ack, {});
    asio::write(client, asio::buffer(*ack));
    RecordCipher sender(key, Direction::ClientToServer, RecordCipher::Mode::Seal, 2);
    auto encrypted = sender.Seal(Bytes{1, 2, 3, 4, 5});
    Check(encrypted.has_value(), "gameplay active fixture");
    asio::write(client, asio::buffer(*encrypted));
    Check(started.wait_for(2s) == std::future_status::ready, "gameplay handler did not execute");
    ExpectClosed(client, "active gameplay timeout did not close");
    release.set_value();
    server.Worker.Join();
    Check(server.Dispatched == 1, "active gameplay job count");
    OPENSSL_cleanse(key.data(), key.size());
}

#ifdef FOREVER_WORLD_GRANT_TEST
std::string DatabaseFixtureEnv(char const* name)
{
    auto value = std::getenv(name);
    Check(value && *value, "missing isolated World grant fixture environment");
    return value;
}

void DatabaseGrant()
{
    using namespace Forever::Bnet;
    ModernDbOptions options;
    options.Host = "localhost";
    options.User = "root";
    options.Password = DatabaseFixtureEnv("AF_AUTH_TEST_PASSWORD");
    options.Database = DatabaseFixtureEnv("AF_AUTH_TEST_DATABASE");
    options.SharedMemoryName = DatabaseFixtureEnv("AF_AUTH_TEST_MEMORY");
    Check(options.Database == "af_modern_test" && options.SharedMemoryName.starts_with("AFModernTest_"),
        "refusing non-isolated World grant fixture");
    ModernMysqlLibrary library;
    ModernAuthRepository first(options), second(options);
    first.ValidateWorldGrantSchema();
    second.ValidateWorldGrantSchema();
    auto account = first.AccountByLogin("SYNTHETIC@LOCAL");
    Check(account.has_value(), "isolated synthetic account missing");
    auto games = first.GameAccounts(account->Id);
    Check(games.size() == 1 && games[0].Region == 2, "isolated synthetic game scope missing");
    WorldGrantBinding binding{account->Id, static_cast<std::uint32_t>(games[0].Id), 1174470726, 2,
        71619, 0x57696E, 0x783634, 0x576F57};
    auto token = first.IssueWorldGrant(binding);
    Check(token.has_value() && second.LookupWorldGrant(*token) == binding, "isolated World grant missing");

    SyntheticAuthority authority;
    authority.Ticket.assign(token->begin(), token->end());
    std::mutex mutex;
    std::condition_variable rendezvous;
    std::atomic<unsigned> arrived{0};
    auto verifier = [&](ModernAuthRepository& repository) -> ModernWorldAuthGate::Verifier
    {
        return [&, db = &repository](AuthChallenge const& challenge, AuthSessionView const& request)
            -> std::optional<VerifiedWorldAuth>
        {
            // The synthetic wire has packed realm address fields, not the separate game region.
            if (!MatchesWorldRealm(binding, request.Region, request.Site, request.Realm))
                return {};
            auto transcript = Transcript(challenge, request);
            auto proof = Mac(authority.Secret, transcript, 'P');
            if (CRYPTO_memcmp(proof.data(), request.Digest.data(), request.Digest.size()) != 0)
                return {};
            std::string_view ticket(reinterpret_cast<char const*>(request.Ticket.data()), request.Ticket.size());
            if (db->LookupWorldGrant(ticket) != binding)
                return {};
            {
                // Ensure both independent connections completed proof and lookup before consuming.
                std::unique_lock lock(mutex);
                ++arrived;
                rendezvous.notify_all();
                if (!rendezvous.wait_for(lock, 3s, [&] { return arrived == 2; }))
                    return {};
            }
            if (!db->ConsumeWorldGrant(ticket, binding))
                return {};
            auto key = Mac(authority.Secret, transcript, 'K');
            auto signedData = Mac(key, transcript, 'S');
            auto notice = Sign(authority.Signer.get(), signedData);
            VerifiedWorldAuth result(key, std::move(notice), binding);
            OPENSSL_cleanse(key.data(), key.size());
            return result;
        };
    };
    ModernDbOptions rosterOptions = options;
    rosterOptions.Database = DatabaseFixtureEnv("AF_ROSTER_TEST_DATABASE");
    rosterOptions.User = DatabaseFixtureEnv("AF_ROSTER_TEST_USER");
    rosterOptions.Password = DatabaseFixtureEnv("AF_ROSTER_TEST_PASSWORD");
    Check(rosterOptions.Database == "af_modern_characters_test" && rosterOptions.User == "af_roster_readonly",
        "refusing non-isolated TCP roster database");
    ModernCharacterRosterRepository roster(rosterOptions);
    roster.ValidateSchema();
    std::atomic<unsigned> rosterQueries{0};
    // Fixture-only request/response bytes, never production opcodes.
    Bytes const rosterRequest{0xA1, 0xB2, 0xC3, 0xD4};
    auto rosterHandler = [&](WorldIdentity identity, View plaintext) -> std::optional<Bytes>
    {
        if (!std::ranges::equal(plaintext, rosterRequest))
            return {};
        ++rosterQueries;
        auto rows = roster.List(identity);
        if (!rows || rows->size() != 1)
            return {};
        Bytes response{0xD1, 0xD2, 0xD3, 0xD4, 1};
        auto const& row = rows->front();
        response.insert(response.end(), row.Guid.begin(), row.Guid.end());
        response.push_back(static_cast<Byte>(row.Name.size()));
        response.insert(response.end(), row.Name.begin(), row.Name.end());
        return response;
    };
    Server left(verifier(first), binding, 5s, {}, rosterHandler), right(verifier(second), binding, 5s, {}, rosterHandler);
    asio::io_context io;
    {
        tcp::socket bad(io);
        auto challenge = StartClient(bad, left.Endpoint);
        auto payload = SessionPayload(authority, challenge);
        payload[52] ^= 1;
        SendSession(bad, payload);
        ExpectClosed(bad, "incorrect proof accepted");
    }
    {
        tcp::socket bad(io);
        auto challenge = StartClient(bad, right.Endpoint);
        SendSession(bad, SessionPayload(authority, challenge, 71));
        ExpectClosed(bad, "incorrect realm accepted");
    }
    Check(first.LookupWorldGrant(*token) == binding && arrived == 0, "wrong proof or realm consumed grant");
    tcp::socket a(io), b(io);
    auto ca = StartClient(a, left.Endpoint), cb = StartClient(b, right.Endpoint);
    auto pa = SessionPayload(authority, ca), pb = SessionPayload(authority, cb);
    SendSession(a, pa);
    SendSession(b, pb);
    auto read = [](tcp::socket& socket) -> std::optional<Bytes>
    {
        try { return ReadFrame(socket, Protection::Plaintext); }
        catch (boost::system::system_error const&) { return {}; }
    };
    auto ra = read(a), rb = read(b);
    Check(bool(ra) != bool(rb) && arrived == 2 && !first.LookupWorldGrant(*token) &&
        !second.LookupWorldGrant(*token), "durable grant did not have exactly one TCP winner");
    tcp::socket& winner = ra ? a : b;
    auto const& challenge = ra ? ca : cb;
    auto const& payload = ra ? pa : pb;
    auto transcript = Transcript(challenge, *DecodeAuthSession(payload));
    auto k = Mac(authority.Secret, transcript, 'K');
    auto signedData = Mac(k, transcript, 'S');
    auto notice = DecodeFrame(ra ? *ra : *rb, Protection::Plaintext);
    Check(notice.PlaintextOpcode == Codes.EnterEncrypted &&
        VerifySignature(authority.Signer.get(), notice.Payload.subspan(4), signedData), "database winner signature");
    auto ack = EncodePlaintextFrame(Codes.Ack, {});
    Check(ack.has_value(), "database winner ACK");
    asio::write(winner, asio::buffer(*ack));
    RecordCipher sender(k, Direction::ClientToServer, RecordCipher::Mode::Seal, 2);
    RecordCipher receiver(k, Direction::ServerToClient, RecordCipher::Mode::Open, 2);
    auto encrypted = sender.Seal(rosterRequest);
    Check(encrypted.has_value(), "database winner cipher");
    asio::write(winner, asio::buffer(*encrypted));
    Bytes expected{0xD1, 0xD2, 0xD3, 0xD4, 1,
        0x91, 0x5F, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 16};
    std::string_view const expectedName = "AuthorizedRoster";
    expected.insert(expected.end(), expectedName.begin(), expectedName.end());
    Check(receiver.Open(ReadFrame(winner, Protection::Encrypted)) == expected &&
        left.Dispatched + right.Dispatched == 1 && rosterQueries == 1,
        "database winner roster scope or encrypted gameplay response");
    Bytes forged = rosterRequest;
    forged.insert(forged.end(), {0x65, 0, 0, 0});
    auto injection = sender.Seal(forged);
    Check(injection.has_value(), "roster account injection fixture");
    asio::write(winner, asio::buffer(*injection));
    ExpectClosed(winner, "roster account injection accepted");
    Check(rosterQueries == 1, "client-specified account reached roster DB");
    OPENSSL_cleanse(k.data(), k.size());
    tcp::socket replay(io);
    auto fresh = StartClient(replay, right.Endpoint);
    SendSession(replay, SessionPayload(authority, fresh));
    ExpectClosed(replay, "consumed grant replay with fresh proof accepted");
    Check(left.Dispatched + right.Dispatched == 2 && rosterQueries == 1, "database replay dispatched gameplay");
    std::cout << "World durable grant TCP: wrong proof/realm cannot consume, two independent DB connections race, exactly one signed ACK/GCM winner, scoped roster, account payload and replay rejected\n";
}
#endif

int main(int argc, char** argv)
{
    try
    {
#ifdef FOREVER_WORLD_GRANT_TEST
        if (argc == 2 && std::string_view(argv[1]) == "--database")
        {
            DatabaseGrant();
            return 0;
        }
#endif
        Check(argc == 1, "unrecognized World TCP fixture option");
        PositiveAndCorrupt(false);
        PositiveAndCorrupt(true);
        NegativePacketAndTimeout();
        PrematureEncrypted();
        ActiveVerificationTimeout();
        Capacity(true);
        Capacity(false);
        GameplayCapacity(true);
        GameplayCapacity(false);
        ActiveGameplayTimeout();
        std::cout << "Real World TCP: greeting/fragment/coalesce, synthetic signed auth, directional GCM, bounded auth/gameplay replay/timeout/worker rejection passed\n";
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
