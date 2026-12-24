/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_TEST_LOGIN_HTTP_HELPERS_H
#define AZEROTHFOREVER_TEST_LOGIN_HTTP_HELPERS_H

#include "LocalLoginHttp.h"
#include "test_srp2_client.h"
#include <boost/json.hpp>
#include <openssl/evp.h>
#include <stdexcept>

namespace TestLoginHttp
{
using namespace Forever::Bnet;
namespace http = boost::beast::http;
namespace json = boost::json;
using Request = LocalLoginHttp::Request;
using Response = LocalLoginHttp::Response;
inline constexpr std::string_view LoginPath = "/bnetserver/login/";
inline constexpr std::string_view SrpPath = "/bnetserver/login/srp/";
inline constexpr std::string_view AccountsPath = "/bnetserver/gameAccounts/";

inline void Check(bool success, char const* message)
{
    if (!success)
        throw std::runtime_error(message);
}

inline std::string String(json::object const& object, char const* key)
{
    auto const& value = object.at(key).as_string();
    return { value.data(), value.size() };
}

inline json::object ReadJson(Response const& response)
{
    return json::parse(response.body()).as_object();
}

inline json::object Form(std::string_view login)
{
    return {{"platform_id", "Wn64"}, {"program_id", "WoW"}, {"version", "1.60.1.71619"},
        {"inputs", json::array{json::object{{"input_id", "account_name"}, {"value", std::string(login)}}}}};
}

inline Request Get(std::string_view path)
{
    Request request(http::verb::get, std::string(path), 11);
    request.set(http::field::host, "localhost");
    return request;
}

inline Request Post(std::string_view path, json::object const& form, std::string_view session = {})
{
    Request request(http::verb::post, std::string(path), 11);
    request.set(http::field::host, "localhost");
    request.set(http::field::content_type, "application/json;charset=utf-8");
    if (!session.empty())
        request.set(http::field::cookie, "JSESSIONID=" + std::string(session));
    request.body() = json::serialize(form);
    request.prepare_payload();
    return request;
}

template <std::size_t Size>
std::string Hex(std::array<std::uint8_t, Size> const& bytes)
{
    constexpr char digits[] = "0123456789ABCDEF";
    std::string result;
    for (auto b : bytes)
    {
        result += digits[b >> 4];
        result += digits[b & 0x0F];
    }
    return result;
}

template <std::size_t Size>
std::array<std::uint8_t, Size> Unhex(std::string_view text)
{
    Check(!text.empty() && text.size() <= 2 * Size, "invalid response hex width");
    std::array<std::uint8_t, Size> result{};
    std::size_t index = Size * 2 - text.size();
    for (char c : text)
    {
        int value = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        Check(value >= 0, "invalid response hex digit");
        result[index / 2] |= static_cast<std::uint8_t>(value << ((index % 2) ? 0 : 4));
        ++index;
    }
    return result;
}

inline LoginChallengeReply ReadChallenge(Response const& response)
{
    Check(response.result() == http::status::ok, "challenge response failed");
    auto object = ReadJson(response);
    Check(object.at("version").as_int64() == Srp2::Version && object.at("iterations").as_int64() == Srp2::Iterations &&
        String(object, "modulus") == Srp2::ModulusHex() && String(object, "generator") == "02" &&
        String(object, "hash_function") == "SHA-256", "SRP challenge wire parameters differ");
    std::string cookie(response[http::field::set_cookie]);
    Check(cookie.starts_with("JSESSIONID=") && cookie.find("; Secure; HttpOnly; SameSite=None") != std::string::npos,
        "challenge cookie not TLS-bound");
    auto end = cookie.find(';');
    return { cookie.substr(11, end - 11), String(object, "username"),
        Unhex<32>(String(object, "salt")), Unhex<256>(String(object, "public_B")) };
}

inline Request ProofRequest(LoginChallengeReply const& challenge, std::string_view name,
    TestSrp2::ClientProof const& proof)
{
    auto form = Form(name);
    form.at("inputs").as_array().emplace_back(json::object{{"input_id", "public_A"}, {"value", Hex(proof.PublicA)}});
    form.at("inputs").as_array().emplace_back(json::object{{"input_id", "client_evidence_M1"}, {"value", Hex(proof.M1)}});
    return Post(LoginPath, form, challenge.SessionId);
}

inline std::string ReadTicket(Response const& response, Srp2::Proof const& expected)
{
    if (response.result() != http::status::ok)
        throw std::runtime_error("proof HTTP result failed: " + std::to_string(response.result_int()));
    auto object = ReadJson(response);
    Check(String(object, "authentication_state") == "DONE" &&
        Unhex<32>(String(object, "server_evidence_M2")) == expected, "proof M2 differs");
    auto ticket = String(object, "login_ticket");
    Check(ticket.starts_with("TC-") && ticket.size() == 43, "invalid login ticket shape");
    return ticket;
}

inline Request GameAccounts(std::string_view ticket)
{
    std::string input(ticket);
    input += ':';
    std::string encoded((input.size() + 2) / 3 * 4 + 1, '\0');
    int count = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(encoded.data()),
        reinterpret_cast<unsigned char const*>(input.data()), static_cast<int>(input.size()));
    Check(count > 0, "test basic authorization encoding failed");
    encoded.resize(static_cast<std::size_t>(count));
    auto request = Get(AccountsPath);
    request.set(http::field::authorization, "Basic " + encoded);
    return request;
}
}

#endif
