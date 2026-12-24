/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ConnectService.h"
#include "bnet_connect.pb.h"
#include <array>
#include <iostream>
#include <stdexcept>

using namespace Forever::Bnet;
namespace wire = ::forever::bnet::wire;
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;

void Check(bool condition, char const* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

Bytes Request(std::uint32_t method, std::uint32_t token, std::string const& payload = {},
    std::uint32_t hash = ConnectionServiceHash)
{
    wire::Header header;
    header.set_service_id(0);
    header.set_method_id(method);
    header.set_token(token);
    header.set_size(static_cast<std::uint32_t>(payload.size()));
    header.set_service_hash(hash);
    std::string encoded;
    Check(header.SerializeToString(&encoded), "fixture serialize failed");
    Bytes bytes{ Byte(encoded.size() >> 8), Byte(encoded.size()) };
    bytes.insert(bytes.end(), encoded.begin(), encoded.end());
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    return bytes;
}

wire::ConnectResponse ParseConnect(Bytes const& bytes, std::uint32_t token)
{
    RpcFrame frame = DecodeRpcFrame(bytes);
    Check(frame.Status == FrameStatus::Complete && frame.Consumed == bytes.size() &&
        frame.Header.ServiceId == 0xFE && frame.Header.Token == token, "Connect response envelope differs");
    wire::ConnectResponse response;
    Check(response.ParseFromArray(frame.Payload.data(), static_cast<int>(frame.Payload.size())), "Connect proto decode failed");
    wire::Header header;
    auto len = (std::size_t(bytes[0]) << 8) | bytes[1];
    Check(header.ParseFromArray(bytes.data() + 2, static_cast<int>(len)) && header.ciid() == response.ciid(),
        "response ciid mismatch");
    return response;
}

int main()
{
    try
    {
        constexpr std::uint64_t now = 1700000000123ULL;
        ConnectService service({ 1, 2 }, { 3, 4 });
        auto keepAlive = Request(KeepAliveMethod, 9);
        Check(service.Handle(DecodeRpcFrame(keepAlive), now).empty(), "KeepAlive accepted before Connect");
        // Public original service hash 0x65446991, Connect method 1, token 42, empty protobuf ConnectRequest.
        std::array<Byte, 15> fixture{ 0, 13, 0x08, 0, 0x10, 1, 0x18, 42, 0x28, 0, 0x5D, 0x91, 0x69, 0x44, 0x65 };
        auto reply = service.Handle(DecodeRpcFrame(fixture), now);
        auto response = ParseConnect(reply, 42);
        Check(service.IsConnected() && response.server_id().label() == 1 && response.server_id().epoch() == 2 &&
            response.client_id().label() == 3 && response.client_id().epoch() == 4 && response.server_time() == now &&
            response.use_bindless_rpc() && response.ciid() == "0000000100000002-0000000300000004", "Connect fields differ");
        Check(service.Handle(DecodeRpcFrame(fixture), now).empty(), "duplicate Connect accepted");
        auto pong = service.Handle(DecodeRpcFrame(keepAlive), now);
        auto decoded = DecodeRpcFrame(pong);
        Check(decoded.Status == FrameStatus::Complete && decoded.Header.Token == 9 && decoded.Header.ServiceId == 0xFE &&
            decoded.Header.Status == 0 && decoded.Payload.empty(), "KeepAlive response differs");

        ConnectService explicitId({ 1, 2 }, { 3, 4 });
        wire::ConnectRequest request;
        request.mutable_client_id()->set_label(5);
        request.mutable_client_id()->set_epoch(6);
        auto custom = Request(ConnectMethod, 66, request.SerializeAsString());
        response = ParseConnect(explicitId.Handle(DecodeRpcFrame(custom), now), 66);
        Check(response.client_id().label() == 5 && response.client_id().epoch() == 6, "client transport ID not reflected");

        ConnectService rejected({ 1, 2 }, { 3, 4 });
        auto invalidHash = Request(ConnectMethod, 1, {}, 123);
        Check(rejected.Handle(DecodeRpcFrame(invalidHash), now).empty(), "unknown service accepted");
        wire::ConnectRequest nonbindless;
        nonbindless.set_use_bindless_rpc(false);
        auto nonbindlessBytes = Request(ConnectMethod, 1, nonbindless.SerializeAsString());
        Check(rejected.Handle(DecodeRpcFrame(nonbindlessBytes), now).empty(), "unsupported binding accepted");
        wire::ConnectRequest binds;
        binds.mutable_bind_request()->add_deprecated_imported_service_hash(42);
        auto bindBytes = Request(ConnectMethod, 1, binds.SerializeAsString());
        Check(rejected.Handle(DecodeRpcFrame(bindBytes), now).empty(), "nonempty bind accepted");
        auto truncated = Request(ConnectMethod, 1, std::string("\x0a\x02\x08", 3));
        Check(rejected.Handle(DecodeRpcFrame(truncated), now).empty(), "malformed protobuf accepted");
        auto missing = Request(ConnectMethod, 1, std::string("\x0a\x02\x08\x01", 4));
        Check(rejected.Handle(DecodeRpcFrame(missing), now).empty(), "missing nested required field accepted");
        Check(!rejected.IsConnected(), "rejected connection advanced state");
        std::cout << "BNet Connect: typed protobuf, transport IDs, token, KeepAlive and negative state passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
