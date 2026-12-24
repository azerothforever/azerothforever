/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_TEST_BNET_WIRE_H
#define AZEROTHFOREVER_TEST_BNET_WIRE_H

#include "BnetRpcFrame.h"
#include "bnet_connect.pb.h"
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#include <stdexcept>
#include <vector>

namespace TestWire
{
namespace wire = ::forever::bnet::wire;
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;

inline void Check(bool success, char const* message)
{
    if (!success)
        throw std::runtime_error(message);
}

inline Bytes Encode(wire::Header const& header, std::string const& payload = {})
{
    std::string encoded;
    Check(header.SerializeToString(&encoded) && encoded.size() <= 65535, "fixture header encode failed");
    Bytes bytes{ Byte(encoded.size() >> 8), Byte(encoded.size()) };
    bytes.insert(bytes.end(), encoded.begin(), encoded.end());
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    return bytes;
}

inline Bytes Request(std::uint32_t hash, std::uint32_t method, std::uint32_t token,
    std::string const& payload = {})
{
    wire::Header header;
    header.set_service_id(0);
    header.set_service_hash(hash);
    header.set_method_id(method);
    header.set_token(token);
    header.set_size(static_cast<std::uint32_t>(payload.size()));
    return Encode(header, payload);
}

inline Bytes Ack(std::uint32_t token)
{
    wire::Header header;
    header.set_service_id(0xFE);
    header.set_token(token);
    header.set_status(0);
    return Encode(header);
}

template <class Stream>
Bytes Read(Stream& stream)
{
    Bytes buffer(2);
    boost::asio::read(stream, boost::asio::buffer(buffer));
    for (;;)
    {
        auto parsed = Forever::Bnet::DecodeRpcFrame(buffer);
        if (parsed.Status == Forever::Bnet::FrameStatus::Complete)
        {
            Check(parsed.Consumed == buffer.size(), "RPC fixture frame length mismatch");
            return buffer;
        }
        std::size_t previous = buffer.size();
        Check(parsed.Status == Forever::Bnet::FrameStatus::Incomplete && parsed.RequiredBytes > previous &&
            parsed.RequiredBytes <= 2 + 65535 + Forever::Bnet::MaxRpcPayloadBytes, "invalid RPC fixture envelope");
        buffer.resize(parsed.RequiredBytes);
        boost::asio::read(stream, boost::asio::buffer(buffer.data() + previous, buffer.size() - previous));
    }
}

template <class Stream>
void Send(Stream& stream, Bytes const& bytes)
{
    boost::asio::write(stream, boost::asio::buffer(bytes));
}

inline wire::Header Header(Bytes const& bytes)
{
    Check(bytes.size() >= 2, "RPC header prefix missing");
    auto length = (std::size_t(bytes[0]) << 8) | bytes[1];
    wire::Header header;
    Check(length <= bytes.size() - 2 && header.ParseFromArray(bytes.data() + 2, static_cast<int>(length)),
        "RPC generated header decode failed");
    return header;
}

template <class Message>
Message Payload(Bytes const& bytes)
{
    auto frame = Forever::Bnet::DecodeRpcFrame(bytes);
    Message message;
    Check(frame.Status == Forever::Bnet::FrameStatus::Complete &&
        message.ParseFromArray(frame.Payload.data(), static_cast<int>(frame.Payload.size())),
        "RPC generated payload decode failed");
    return message;
}
}

#endif
