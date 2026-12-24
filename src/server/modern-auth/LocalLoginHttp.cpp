/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "LocalLoginHttp.h"
#include <boost/json.hpp>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>

namespace Forever::Bnet
{
namespace http = boost::beast::http;
namespace json = boost::json;
namespace
{
using Request = LocalLoginHttp::Request;
using Response = LocalLoginHttp::Response;
constexpr std::string_view FormPath = "/bnetserver/login/";
constexpr std::string_view SrpPath = "/bnetserver/login/srp/";
constexpr std::string_view AccountsPath = "/bnetserver/gameAccounts/";
constexpr char CookieAttributes[] = "; Path=/bnetserver; Secure; HttpOnly; SameSite=None";

std::string_view View(boost::beast::string_view value)
{
    return { value.data(), value.size() };
}

std::string_view View(json::string const& value)
{
    return { value.data(), value.size() };
}

std::optional<std::string_view> UniqueHeader(Request const& request, http::field field)
{
    std::optional<std::string_view> value;
    for (auto const& header : request.base())
        if (header.name() == field)
        {
            if (value)
                return {};
            value = View(header.value());
        }
    return value;
}

std::string_view Trim(std::string_view value)
{
    auto first = value.find_first_not_of(" \t");
    if (first == std::string_view::npos)
        return {};
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

std::optional<std::string_view> SessionCookie(Request const& request)
{
    auto cookie = UniqueHeader(request, http::field::cookie);
    if (!cookie)
        return {};
    std::optional<std::string_view> session;
    auto remaining = *cookie;
    while (!remaining.empty())
    {
        auto end = remaining.find(';');
        auto part = Trim(remaining.substr(0, end));
        auto separator = part.find('=');
        if (separator != std::string_view::npos && Trim(part.substr(0, separator)) == "JSESSIONID")
        {
            if (session)
                return {};
            session = Trim(part.substr(separator + 1));
        }
        if (end == std::string_view::npos)
            break;
        remaining.remove_prefix(end + 1);
    }
    return session;
}

std::optional<std::string> BasicTicket(Request const& request)
{
    auto auth = UniqueHeader(request, http::field::authorization);
    if (!auth || auth->size() < 6 || !boost::beast::iequals(auth->substr(0, 6), "Basic "))
        return {};
    auto data = auth->substr(6);
    if (data.empty() || data.size() > 128 || data.size() % 4)
        return {};
    auto pad = data.find('=');
    auto alphabet = data.substr(0, pad);
    if (alphabet.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") !=
        std::string_view::npos)
        return {};
    std::size_t padding = pad == std::string_view::npos ? 0 : data.size() - pad;
    if (padding > 2 || (padding && data.substr(pad).find_first_not_of('=') != std::string_view::npos))
        return {};
    std::string decoded(data.size() / 4 * 3, '\0');
    int count = EVP_DecodeBlock(reinterpret_cast<unsigned char*>(decoded.data()),
        reinterpret_cast<unsigned char const*>(data.data()), static_cast<int>(data.size()));
    if (count < 0 || static_cast<std::size_t>(count) < padding)
    {
        OPENSSL_cleanse(decoded.data(), decoded.size());
        return {};
    }
    decoded.resize(static_cast<std::size_t>(count) - padding);
    if (decoded.ends_with(':'))
        decoded.pop_back();
    return decoded;
}

Response JsonReply(Request const& request, http::status status, json::object body)
{
    Response response(status, request.version());
    response.set(http::field::content_type, "application/json;charset=utf-8");
    response.set(http::field::cache_control, "no-store");
    response.set("X-Content-Type-Options", "nosniff");
    response.keep_alive(request.keep_alive());
    response.body() = json::serialize(body);
    response.prepare_payload();
    return response;
}

Response Failed(Request const& request)
{
    return JsonReply(request, http::status::ok, {{"authentication_state", "DONE"}});
}

Response BadForm(Request const& request)
{
    return JsonReply(request, http::status::bad_request,
        {{"authentication_state", "LOGIN"}, {"error_code", "UNABLE_TO_DECODE"}});
}

void ClearCookie(Response& response)
{
    response.set(http::field::set_cookie, std::string("JSESSIONID=; Max-Age=0") + CookieAttributes);
}

std::optional<std::string_view> StringField(json::object const& object, char const* name, std::size_t limit)
{
    auto value = object.if_contains(name);
    if (!value || !value->is_string() || value->as_string().size() > limit)
        return {};
    return View(value->as_string());
}

struct Form
{
    std::string Login;
    std::string PublicA;
    std::string Proof;
};

std::optional<Form> ParseForm(Request const& request)
{
    auto type = UniqueHeader(request, http::field::content_type);
    if (!type || !(boost::beast::iequals(*type, "application/json") ||
        (type->size() > 17 && boost::beast::iequals(type->substr(0, 17), "application/json;"))) ||
        request.body().size() > LocalLoginHttp::BodyLimit)
        return {};
    boost::system::error_code error;
    auto parsed = json::parse(request.body(), error);
    if (error || !parsed.is_object())
        return {};
    auto const& object = parsed.as_object();
    for (auto name : { "platform_id", "program_id", "version" })
    {
        auto field = StringField(object, name, 64);
        if (!field || field->empty())
            return {};
    }
    auto input = object.if_contains("inputs");
    if (!input || !input->is_array() || input->as_array().size() > 8)
        return {};
    std::map<std::string, std::string, std::less<>> fields;
    for (auto const& item : input->as_array())
    {
        if (!item.is_object())
            return {};
        auto id = StringField(item.as_object(), "input_id", 64);
        auto value = StringField(item.as_object(), "value", 1024);
        if (!id || id->empty() || !value || (*id == "password" && !value->empty()) ||
            !fields.emplace(*id, *value).second)
            return {};
    }
    auto account = fields.find("account_name");
    auto password = fields.find("password");
    if (account == fields.end() || account->second.empty() || account->second.size() > 70 ||
        (password != fields.end() && !password->second.empty()))
        return {};
    return Form{ account->second, fields["public_A"], fields["client_evidence_M1"] };
}

int Nibble(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

template <std::size_t Size>
std::optional<std::array<std::uint8_t, Size>> DecodePositiveHex(std::string_view value)
{
    if (value.empty() || value.size() > Size * 2)
        return {};
    std::array<std::uint8_t, Size> result{};
    std::size_t index = Size * 2 - value.size();
    for (char c : value)
    {
        int nibble = Nibble(c);
        if (nibble < 0)
            return {};
        result[index / 2] |= static_cast<std::uint8_t>(nibble << ((index % 2) ? 0 : 4));
        ++index;
    }
    return result;
}

template <std::size_t Size>
std::string Hex(std::array<std::uint8_t, Size> const& bytes, bool minimal = false)
{
    constexpr char digits[] = "0123456789ABCDEF";
    auto begin = bytes.begin();
    if (minimal)
        while (begin + 1 != bytes.end() && !*begin)
            ++begin;
    std::string hex;
    hex.reserve(static_cast<std::size_t>(bytes.end() - begin) * 2);
    for (; begin != bytes.end(); ++begin)
    {
        hex += digits[*begin >> 4];
        hex += digits[*begin & 0xF];
    }
    return hex;
}
}

LocalLoginHttp::LocalLoginHttp(LocalLoginService& login, std::string httpsOrigin, GameAccounts accounts,
    LoginHttpLimits limits)
    : _login(login), _origin(std::move(httpsOrigin)), _accounts(std::move(accounts)), _limits(limits)
{
    if (!_origin.starts_with("https://") || _origin.size() <= 8 || _origin.size() > 255 ||
        _origin.substr(8).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:[]") !=
            std::string::npos || !_accounts || !limits.SourceRequests || !limits.AccountRequests || !limits.Capacity ||
        limits.Window <= std::chrono::seconds::zero() || limits.Window > std::chrono::hours(1))
        throw std::invalid_argument("Invalid local HTTPS login configuration");
}

bool LocalLoginHttp::Allow(std::string key, unsigned limit, TimePoint now)
{
    std::lock_guard lock(_mutex);
    std::erase_if(_counters, [now](auto const& entry) { return now >= entry.second.Expires; });
    auto it = _counters.find(key);
    if (it == _counters.end())
    {
        if (_counters.size() >= _limits.Capacity)
            return false;
        it = _counters.emplace(std::move(key), Counter{ 0, now + _limits.Window }).first;
    }
    if (it->second.Count >= limit)
        return false;
    ++it->second.Count;
    return true;
}

LocalLoginHttp::Response LocalLoginHttp::Handle(Request const& request, std::string_view remoteAddress, TimePoint now)
{
    try
    {
        return Dispatch(request, remoteAddress, now);
    }
    catch (std::exception const&)
    {
        // Never emit parser errors, account data, credentials, proof, cookie or token in a response/log.
        return JsonReply(request, http::status::internal_server_error, {{"authentication_state", "LOGIN"}});
    }
}

LocalLoginHttp::Response LocalLoginHttp::Dispatch(Request const& request, std::string_view remoteAddress, TimePoint now)
{
    if (request.body().size() > BodyLimit || remoteAddress.empty() || remoteAddress.size() > 64)
        return BadForm(request);
    auto path = View(request.target());
    if (path != FormPath && path != SrpPath && path != AccountsPath)
        return JsonReply(request, http::status::not_found, {});
    if (!Allow("I:" + std::string(remoteAddress), _limits.SourceRequests, now))
        return JsonReply(request, http::status::too_many_requests, {{"authentication_state", "LOGIN"}});

    if (path == FormPath && request.method() == http::verb::get)
    {
        json::array inputs{ json::object{{"input_id", "account_name"}, {"type", "text"},
            {"label", "Account"}, {"max_length", 70}},
            json::object{{"input_id", "password"}, {"type", "password"}, {"label", "Password"}, {"max_length", 1024}},
            json::object{{"input_id", "log_in_submit"}, {"type", "submit"}, {"label", "Log In"}} };
        return JsonReply(request, http::status::ok,
            {{"type", "LOGIN_FORM"}, {"inputs", std::move(inputs)}, {"srp_url", _origin + std::string(SrpPath)}});
    }
    if (path == AccountsPath && request.method() == http::verb::get)
    {
        auto ticket = BasicTicket(request);
        struct WipeTicket
        {
            std::optional<std::string>& Value;
            ~WipeTicket() { if (Value) OPENSSL_cleanse(Value->data(), Value->size()); }
        } wipe{ ticket };
        auto id = ticket ? _login.LookupTicket(*ticket, now) : std::optional<LoginTicketStore::AccountId>{};
        if (!id)
            return JsonReply(request, http::status::unauthorized, {});
        auto authorized = _accounts(*id);
        if (authorized.size() > 64)
            throw std::runtime_error("Local account list exceeds bound");
        json::array accounts;
        for (auto const& account : authorized)
        {
            if (account.DisplayName.empty() || account.DisplayName.size() > 128)
                throw std::runtime_error("Invalid authorized game account");
            accounts.emplace_back(json::object{{"display_name", account.DisplayName}, {"expansion", account.Expansion},
                {"is_suspended", account.Suspended}, {"is_banned", account.Banned}});
        }
        return JsonReply(request, http::status::ok, {{"game_accounts", std::move(accounts)}});
    }
    if ((path != FormPath && path != SrpPath) || request.method() != http::verb::post)
        return JsonReply(request, http::status::method_not_allowed, {});

    bool proofRequest = path == FormPath;
    auto session = proofRequest ? SessionCookie(request) : std::optional<std::string_view>{};
    auto form = ParseForm(request);
    if (!form)
    {
        auto response = BadForm(request);
        if (session)
        {
            _login.DiscardChallenge(*session);
            ClearCookie(response);
        }
        return response;
    }
    auto normalized = NormalizeLocalLogin(form->Login);
    if (normalized && !Allow("A:" + *normalized, _limits.AccountRequests, now))
    {
        auto response = JsonReply(request, http::status::too_many_requests, {{"authentication_state", "LOGIN"}});
        if (session)
        {
            _login.DiscardChallenge(*session);
            ClearCookie(response);
        }
        return response;
    }
    if (!proofRequest)
    {
        auto challenge = _login.Begin(form->Login, now);
        if (!challenge)
            return Failed(request);
        auto response = JsonReply(request, http::status::ok, {{"version", Srp2::Version},
            {"iterations", Srp2::Iterations}, {"modulus", std::string(Srp2::ModulusHex())}, {"generator", "02"},
            {"hash_function", "SHA-256"}, {"username", challenge->Username}, {"salt", Hex(challenge->Salt)},
            {"public_B", Hex(challenge->PublicB, true)}});
        response.set(http::field::set_cookie, "JSESSIONID=" + challenge->SessionId + CookieAttributes);
        return response;
    }

    if (!session)
        return Failed(request);
    auto publicA = DecodePositiveHex<256>(form->PublicA);
    auto proof = DecodePositiveHex<32>(form->Proof);
    if (!publicA || !proof)
    {
        _login.DiscardChallenge(*session);
        auto response = BadForm(request);
        ClearCookie(response);
        return response;
    }
    auto success = _login.Complete(*session, form->Login, *publicA, *proof, now);
    auto response = success ? JsonReply(request, http::status::ok, {{"authentication_state", "DONE"},
        {"login_ticket", success->Ticket}, {"server_evidence_M2", Hex(success->ServerProof, true)}}) : Failed(request);
    ClearCookie(response);
    return response;
}
}
