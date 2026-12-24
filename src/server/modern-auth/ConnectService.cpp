/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ConnectService.h"
#include "ProtoEnvelope.h"
#include <format>
#include <stdexcept>

namespace Forever::Bnet
{
namespace wire = ::forever::bnet::wire;

ConnectService::ConnectService(TransportId server, TransportId session) : _server(server), _session(session)
{
    if (!server.Label || !server.Epoch || !session.Label || !session.Epoch)
        throw std::invalid_argument("Transport IDs must be initialized");
}

std::vector<std::uint8_t> ConnectService::Handle(RpcFrame const& request, std::uint64_t nowMilliseconds)
{
    if (request.Status != FrameStatus::Complete || request.Header.ServiceId != 0 || request.Header.Status ||
        request.Header.ServiceHash != ConnectionServiceHash || !request.Header.MethodId ||
        request.Payload.size() != request.Header.PayloadSize || request.Payload.size() > MaxRpcPayloadBytes)
        return {};
    wire::Header header;
    header.set_service_id(0xFE);
    header.set_token(request.Header.Token);
    if (request.Header.MethodId == KeepAliveMethod)
    {
        if (!_connected || !request.Payload.empty())
            return {};
        header.set_status(0);
        header.set_ciid(_ciid);
        return Detail::Encode(header);
    }
    if (_connected || request.Header.MethodId != ConnectMethod)
        return {};

    wire::ConnectRequest connect;
    if (!connect.ParseFromArray(request.Payload.data(), static_cast<int>(request.Payload.size())) ||
        !connect.use_bindless_rpc())
        return {};
    if (connect.has_bind_request())
    {
        auto const& bind = connect.bind_request();
        if (bind.deprecated_imported_service_hash_size() || bind.deprecated_exported_service_size() ||
            bind.exported_service_size() || bind.imported_service_size())
            return {};
    }
    wire::ConnectResponse response;
    response.mutable_server_id()->set_label(_server.Label);
    response.mutable_server_id()->set_epoch(_server.Epoch);
    auto* client = response.mutable_client_id();
    if (connect.has_client_id())
        client->CopyFrom(connect.client_id());
    else
    {
        client->set_label(_session.Label);
        client->set_epoch(_session.Epoch);
    }
    std::string ciid = std::format("{:08X}{:08X}-{:08X}{:08X}", _server.Label, _server.Epoch,
        client->label(), client->epoch());
    response.set_server_time(nowMilliseconds);
    response.set_use_bindless_rpc(true);
    response.set_ciid(ciid);
    std::string payload;
    if (!response.SerializeToString(&payload) || payload.size() > MaxRpcPayloadBytes)
        return {};
    header.set_size(static_cast<std::uint32_t>(payload.size()));
    header.set_ciid(ciid);
    auto result = Detail::Encode(header, payload);
    if (!result.empty())
    {
        _ciid = std::move(ciid);
        _connected = true;
    }
    return result;
}
}
