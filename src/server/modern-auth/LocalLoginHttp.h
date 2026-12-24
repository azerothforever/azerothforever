/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AZEROTHFOREVER_BNET_LOCAL_LOGIN_HTTP_H
#define AZEROTHFOREVER_BNET_LOCAL_LOGIN_HTTP_H

#include "LocalLoginService.h"
#include <boost/beast/http.hpp>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace Forever::Bnet
{
struct LocalGameAccount
{
    std::string DisplayName;
    std::uint32_t Expansion;
    bool Suspended = false;
    bool Banned = false;
};

struct LoginHttpLimits
{
    unsigned SourceRequests = 60;
    unsigned AccountRequests = 10;
    std::size_t Capacity = 1024;
    std::chrono::seconds Window = std::chrono::seconds(60);
};

// This router is called only by the authenticated TLS transport; remoteAddress is taken from the socket.
class LocalLoginHttp
{
public:
    using Request = boost::beast::http::request<boost::beast::http::string_body>;
    using Response = boost::beast::http::response<boost::beast::http::string_body>;
    using TimePoint = LoginTicketStore::TimePoint;
    using GameAccounts = std::function<std::vector<LocalGameAccount>(LoginTicketStore::AccountId)>;

    static constexpr std::size_t BodyLimit = 8192;
    static constexpr std::size_t HeaderLimit = 8192;

    LocalLoginHttp(LocalLoginService& login, std::string httpsOrigin, GameAccounts accounts,
        LoginHttpLimits limits = {});
    Response Handle(Request const& request, std::string_view remoteAddress, TimePoint now);

private:
    struct Counter
    {
        unsigned Count;
        TimePoint Expires;
    };
    bool Allow(std::string key, unsigned limit, TimePoint now);
    Response Dispatch(Request const& request, std::string_view remoteAddress, TimePoint now);

    LocalLoginService& _login;
    std::string _origin;
    GameAccounts _accounts;
    LoginHttpLimits const _limits;
    std::mutex _mutex;
    std::map<std::string, Counter, std::less<>> _counters;
};
}

#endif
