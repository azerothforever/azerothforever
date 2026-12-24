/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernBnetSession.h"
#include "ForeverClientBuild.h"
#include "ProtoEnvelope.h"
#include "bnet_auth_v2.pb.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdexcept>
#include <utility>

namespace Forever::Bnet
{
namespace wire = ::forever::bnet::wire;
namespace
{
constexpr std::uint32_t Ok = 0;
constexpr std::uint32_t Denied = 3;
constexpr std::uint32_t BadVersion = 0x1C;
constexpr std::uint32_t BadProgram = 0x4D;
constexpr std::uint32_t BadLocale = 0x4E;
constexpr std::uint32_t BadPlatform = 0x4F;
constexpr std::uint32_t InvalidMethod = 0xBC3;
constexpr std::uint32_t MalformedRequest = 0xBC5;
constexpr std::uint32_t NotImplemented = 0xBC7;
constexpr std::uint32_t LogonMethod = 1;
constexpr std::uint32_t VerifyMethod = 2;
constexpr std::uint32_t GenerateMethod = 3;
constexpr std::uint32_t LogonCompleteMethod = 1;
constexpr std::uint32_t ExternalChallengeMethod = 4;

std::uint32_t IdentityError(BuildIdentityStatus value)
{
    switch (value)
    {
        case BuildIdentityStatus::TargetIdentity: return Ok;
        case BuildIdentityStatus::UnsupportedBuild: return BadVersion;
        case BuildIdentityStatus::UnsupportedProgram: return BadProgram;
        case BuildIdentityStatus::UnsupportedPlatform: return BadPlatform;
        case BuildIdentityStatus::UnsupportedLocale: return BadLocale;
    }
    return Denied;
}
}

ModernBnetSession::ModernBnetSession(TransportId server, TransportId session, LocalLoginService& login,
    std::string httpsLoginUrl, GameAccounts accounts, std::shared_ptr<ModernRealmCatalog const> catalog)
    : _connect(server, session), _login(login), _httpsLoginUrl(std::move(httpsLoginUrl)), _accounts(std::move(accounts)),
      _utilities(std::move(catalog))
{
    constexpr std::string_view suffix = "/bnetserver/login/";
    if (!_httpsLoginUrl.starts_with("https://") || !_httpsLoginUrl.ends_with(suffix) ||
        _httpsLoginUrl.size() <= 8 + suffix.size() || _httpsLoginUrl.size() > 512 || !_accounts)
        throw std::invalid_argument("Invalid modern BNet login configuration");
    std::string_view authority(_httpsLoginUrl.data() + 8, _httpsLoginUrl.size() - 8 - suffix.size());
    if (authority.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:[]") !=
        std::string_view::npos)
        throw std::invalid_argument("Invalid HTTPS login authority");
}

ModernBnetSession::~ModernBnetSession()
{
    OPENSSL_cleanse(_sessionKey.data(), _sessionKey.size());
}

ModernBnetSession::Reply ModernBnetSession::Status(std::uint32_t token, std::uint32_t error, std::string_view payload) const
{
    if (payload.size() > MaxRpcPayloadBytes || (error && !payload.empty()))
        return {};
    wire::Header header;
    header.set_service_id(0xFE);
    header.set_token(token);
    header.set_status(error);
    header.set_size(static_cast<std::uint32_t>(payload.size()));
    header.set_ciid(std::string(_connect.Ciid()));
    auto reply = Detail::Encode(header, payload);
    if (reply.empty())
        return {};
    return reply;
}

ModernBnetSession::Reply ModernBnetSession::NotifyAndReply(std::uint32_t token, std::uint32_t method,
    std::string const& payload, bool ackFirst)
{
    if (_pendingAcks.size() >= 2 || payload.empty() || payload.size() > MaxRpcPayloadBytes)
        return {};
    auto reply = Status(token, Ok);
    if (!reply)
        return {};
    std::uint32_t notificationToken = _nextNotification++;
    wire::Header header;
    header.set_service_id(0);
    header.set_service_hash(AuthenticationListenerV2Hash);
    header.set_method_id(method);
    header.set_token(notificationToken);
    header.set_size(static_cast<std::uint32_t>(payload.size()));
    header.set_ciid(std::string(_connect.Ciid()));
    auto notification = Detail::Encode(header, payload);
    if (notification.empty() || !_pendingAcks.insert(notificationToken).second)
        return {};
    if (ackFirst)
    {
        reply->insert(reply->end(), notification.begin(), notification.end());
        return reply;
    }
    notification.insert(notification.end(), reply->begin(), reply->end());
    return notification;
}

ModernBnetSession::Reply ModernBnetSession::Challenge(std::uint32_t token)
{
    wire::ExternalChallengeNotification notification;
    notification.set_payload_type("web_auth_url");
    notification.set_payload(_httpsLoginUrl);
    std::string payload;
    if (!notification.SerializeToString(&payload))
        return {};
    return NotifyAndReply(token, ExternalChallengeMethod, payload, false);
}

ModernBnetSession::Reply ModernBnetSession::Authenticate(std::uint32_t token, std::string_view ticket, TimePoint now)
{
    auto id = _login.ConsumeTicket(ticket, now);
    if (!id)
        return {};
    auto accounts = _accounts(*id);
    if (accounts.size() > 64)
        throw std::runtime_error("Modern BNet account list exceeds bound");
    wire::LogonCompleteNotification notification;
    notification.set_error_code(Ok);
    auto* record = notification.mutable_record();
    record->set_account_id(*id);
    std::set<std::uint64_t> unique;
    for (auto const& account : accounts)
    {
        if (!account.Id || !account.Region || !unique.insert(account.Id).second)
            throw std::runtime_error("Invalid authorized game account mapping");
        auto* game = record->add_game_account();
        game->set_id(account.Id);
        game->set_title_id(WoWTitleId);
        game->set_region(account.Region);
    }
    if (RAND_bytes(_sessionKey.data(), static_cast<int>(_sessionKey.size())) != 1)
        throw std::runtime_error("Modern session key generation failed");
    record->set_session_key(reinterpret_cast<char const*>(_sessionKey.data()), _sessionKey.size());
    std::string payload;
    bool serialized = notification.SerializeToString(&payload);
    auto* key = record->mutable_session_key();
    OPENSSL_cleanse(key->data(), key->size());
    if (!serialized)
        return {};
    auto reply = NotifyAndReply(token, LogonCompleteMethod, payload, true);
    OPENSSL_cleanse(payload.data(), payload.size());
    if (reply)
    {
        _account = *id;
        _state = State::Authenticated;
    }
    return reply;
}

ModernBnetSession::Reply ModernBnetSession::Handle(RpcFrame const& frame, TimePoint now, std::uint64_t nowMilliseconds)
{
    if (frame.Status != FrameStatus::Complete || frame.Payload.size() != frame.Header.PayloadSize ||
        frame.Payload.size() > MaxRpcPayloadBytes)
        return {};
    if (frame.Header.ServiceId == 0xFE)
    {
        if (!_connect.IsConnected() || !frame.Payload.empty() || frame.Header.MethodId || frame.Header.ServiceHash ||
            frame.Header.Status.value_or(Ok) != Ok || !_pendingAcks.erase(frame.Header.Token))
            return {};
        return Bytes{}; // recognized listener acknowledgement, no response
    }
    if (frame.Header.ServiceId || frame.Header.Status || !frame.Header.ServiceHash || !frame.Header.MethodId)
        return {};
    if (frame.Header.ServiceHash == ConnectionServiceHash)
    {
        auto reply = _connect.Handle(frame, nowMilliseconds);
        if (reply.empty())
            return {};
        return reply;
    }
    if (!_connect.IsConnected())
        return {};
    std::uint32_t method = *frame.Header.MethodId & 0x3FFFFFFF;
    std::uint32_t token = frame.Header.Token;
    if (frame.Header.ServiceHash == GameUtilitiesV2Hash)
    {
        if (_state != State::Authenticated || !_account)
            return Status(token, Denied);
        auto currentAccounts = _accounts(*_account);
        auto result = _utilities.Handle(method, frame.Payload, currentAccounts);
        return Status(token, result.Status, result.Payload);
    }
    if (frame.Header.ServiceHash != AuthenticationServiceV2Hash)
        return {};
    if (method == LogonMethod)
    {
        if (_state != State::Fresh)
            return Status(token, Denied);
        wire::AuthLogonRequest request;
        if (!request.ParseFromArray(frame.Payload.data(), static_cast<int>(frame.Payload.size())) ||
            !request.has_title_id() || !request.has_platform() || !request.has_locale() || !request.has_application_version())
            return Status(token, MalformedRequest);
        auto identity = ValidateTargetIdentity(request.application_version(), request.title_id() == WoWTitleId ? "WoW" : "",
            request.platform(), request.locale());
        if (identity != BuildIdentityStatus::TargetIdentity)
            return Status(token, IdentityError(identity));
        _state = State::AwaitingToken;
        _expires = now + std::chrono::minutes(5);
        if (request.has_logon_options() && !request.logon_options().auth_token().empty())
        {
            ++_attempts;
            if (auto reply = Authenticate(token, request.logon_options().auth_token(), now))
                return reply;
        }
        return Challenge(token);
    }
    if (method == VerifyMethod)
    {
        if (_state != State::AwaitingToken)
            return Status(token, Denied);
        if (now >= _expires || _attempts >= 5)
        {
            _state = State::Rejected;
            return Status(token, Denied);
        }
        ++_attempts;
        wire::VerifyAuthTokenRequest request;
        if (!request.ParseFromArray(frame.Payload.data(), static_cast<int>(frame.Payload.size())))
            return Status(token, MalformedRequest);
        if (!request.has_auth_token())
            return Status(token, Denied);
        if (auto reply = Authenticate(token, request.auth_token(), now))
            return reply;
        return Status(token, Denied);
    }
    if (method == GenerateMethod)
        return Status(token, _state == State::Authenticated ? NotImplemented : Denied);
    return Status(token, InvalidMethod);
}
}
