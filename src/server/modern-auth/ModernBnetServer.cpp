/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ModernServerOptions.h"
#include "ModernBnetSession.h"
#include "LoginHttpsConnection.h"
#include "BnetRpcConnection.h"
#include "BoundedDispatch.h"
#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>
#include <openssl/crypto.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace Forever::Bnet
{
namespace
{
namespace asio = boost::asio;
namespace ssl = asio::ssl;
using tcp = asio::ip::tcp;
using namespace std::chrono_literals;

void CheckCertificate(ssl::context& context, std::string const& origin)
{
    X509* certificate = SSL_CTX_get0_certificate(context.native_handle());
    if (!certificate || X509_cmp_current_time(X509_get0_notBefore(certificate)) >= 0 ||
        X509_cmp_current_time(X509_get0_notAfter(certificate)) <= 0)
        throw std::runtime_error("Invalid TLS certificate validity");
    int matched = origin.starts_with("https://127.0.0.1:")
        ? X509_check_ip_asc(certificate, "127.0.0.1", 0)
        : X509_check_host(certificate, "localhost", 0, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS, nullptr);
    if (matched != 1)
        throw std::runtime_error("TLS certificate does not match local HTTPS origin");
}

struct PasswordWiper
{
    std::string& Password;
    ~PasswordWiper() { if (!Password.empty()) OPENSSL_cleanse(Password.data(), Password.size()); }
};

class ModernServer
{
public:
    ModernServer(ssl::context& tls, std::shared_ptr<ModernAuthRepository> repository,
        LocalLoginService& login, LocalLoginHttp& router, ModernServerOptions const& options,
        std::shared_ptr<ModernRealmCatalog const> catalog)
        : _tls(tls), _repository(std::move(repository)), _login(login), _router(router), _origin(options.Origin), _catalog(std::move(catalog)),
          _bnet(_io, tcp::endpoint(asio::ip::address_v4::loopback(), static_cast<unsigned short>(options.BnetPort)), false),
          _https(_io, tcp::endpoint(asio::ip::address_v4::loopback(), static_cast<unsigned short>(options.HttpsPort)), false),
          _signals(_io, SIGINT, SIGTERM)
    {
        auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        if (seconds <= 0 || static_cast<std::uint64_t>(seconds) > std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error("Invalid BNet epoch");
        _epoch = static_cast<std::uint32_t>(seconds);
#ifdef SIGBREAK
        _signals.add(SIGBREAK);
#endif
    }

    int Run()
    {
        _signals.async_wait([this](boost::system::error_code const& error, int)
        {
            if (!error) Stop();
        });
        AcceptBnet();
        AcceptHttps();
        std::cout << "AzerothForever modern bnetserver listening on configured loopback ports" << std::endl;
        try
        {
            _io.run();
        }
        catch (...)
        {
            _failed = true;
            Stop();
            _io.restart();
            _io.poll();
        }
        _workers.Join();
        // A worker may have posted its cancelled completion after the last I/O callback.
        _io.restart();
        _io.run();
        return _failed ? 1 : 0;
    }

private:
    bool Available()
    {
        std::erase_if(_bnetConnections, [](auto const& c) { return c.expired(); });
        std::erase_if(_httpsConnections, [](auto const& c) { return c.expired(); });
        return !_stopping && _bnetConnections.size() + _httpsConnections.size() < 128;
    }

    void AcceptBnet()
    {
        _bnet.async_accept([this](boost::system::error_code const& error, tcp::socket socket)
        {
            if (error)
            {
                if (!_stopping) { _failed = true; Stop(); }
                return;
            }
            if (Available())
            {
                if (_nextLabel == std::numeric_limits<std::uint32_t>::max())
                {
                    _failed = true;
                    return Stop();
                }
                auto session = std::make_shared<ModernBnetSession>(TransportId{1, _epoch},
                    TransportId{_nextLabel++, _epoch}, _login, _origin + "/bnetserver/login/",
                    [repo = _repository](std::uint64_t id)
                    {
                        std::vector<AuthorizedGameAccount> result;
                        for (auto const& account : repo->GameAccounts(id))
                            result.push_back({ account.Id, account.Region });
                        return result;
                    }, _catalog);
                auto connection = std::make_shared<BnetRpcConnection>(std::move(socket), _tls,
                    [session](RpcFrame const& frame)
                    {
                        auto wall = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch()).count();
                        return session->Handle(frame, LoginTicketStore::Clock::now(), static_cast<std::uint64_t>(wall));
                    }, 10s, &_workers);
                _bnetConnections.emplace_back(connection);
                connection->Start();
            }
            if (!_stopping) AcceptBnet();
        });
    }

    void AcceptHttps()
    {
        _https.async_accept([this](boost::system::error_code const& error, tcp::socket socket)
        {
            if (error)
            {
                if (!_stopping) { _failed = true; Stop(); }
                return;
            }
            if (Available())
            {
                auto connection = std::make_shared<LoginHttpsConnection>(std::move(socket), _tls, _router, 10s, &_workers);
                _httpsConnections.emplace_back(connection);
                connection->Start();
            }
            if (!_stopping) AcceptHttps();
        });
    }

    void Stop()
    {
        if (_stopping)
            return;
        _stopping = true;
        _workers.StopAccepting();
        boost::system::error_code ignored;
        _signals.cancel(ignored);
        _bnet.close(ignored);
        _https.close(ignored);
        for (auto const& weak : _bnetConnections)
            if (auto connection = weak.lock()) connection->Stop();
        for (auto const& weak : _httpsConnections)
            if (auto connection = weak.lock()) connection->Stop();
    }

    asio::io_context _io;
    ssl::context& _tls;
    std::shared_ptr<ModernAuthRepository> _repository;
    LocalLoginService& _login;
    LocalLoginHttp& _router;
    std::string _origin;
    std::shared_ptr<ModernRealmCatalog const> _catalog;
    tcp::acceptor _bnet;
    tcp::acceptor _https;
    asio::signal_set _signals;
    BoundedDispatch _workers{2, 64};
    std::vector<std::weak_ptr<BnetRpcConnection>> _bnetConnections;
    std::vector<std::weak_ptr<LoginHttpsConnection>> _httpsConnections;
    std::uint32_t _epoch = 0;
    std::uint32_t _nextLabel = 2;
    bool _stopping = false;
    bool _failed = false;
};

void Help()
{
    std::cout << "AzerothForever bnetserver (modern 71619 local authentication)\n"
        "  --bnet-port PORT --https-port PORT --https-origin https://localhost:PORT\n"
        "  --cert PEM --key PEM --db-user USER --db-name DATABASE\n"
        "  --db-host HOST [--db-port PORT] --db-ca PEM\n"
#ifdef _WIN32
        "  OR --db-shared-memory NAME (explicit local Windows test transport)\n"
#endif
        "  Set FOREVER_BNET_DB_PASSWORD in the process environment.\n"
        "  --help | --version\n";
}
}
}

int main(int argc, char** argv)
{
    using namespace Forever::Bnet;
    try
    {
        std::vector<std::string_view> args;
        for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
        auto options = ParseModernServerOptions(args);
        if (options.Mode == ModernServerOptions::Action::Help)
        {
            Help();
            return 0;
        }
        if (options.Mode == ModernServerOptions::Action::Version)
        {
            std::cout << "AzerothForever bnetserver modern-auth 71619 (local development)" << std::endl;
            return 0;
        }
        boost::asio::ssl::context tls(boost::asio::ssl::context::tls_server);
        ConfigureServerTls(tls, options.Certificate, options.PrivateKey);
        CheckCertificate(tls, options.Origin);

        auto password = std::getenv("FOREVER_BNET_DB_PASSWORD");
        if (!password || !*password)
            throw std::runtime_error("Missing database credential");
        options.Database.Password = password;
        PasswordWiper wipe{ options.Database.Password };
        ModernMysqlLibrary mysql;
        auto repository = std::make_shared<ModernAuthRepository>(options.Database);
        OPENSSL_cleanse(options.Database.Password.data(), options.Database.Password.size());
        options.Database.Password.clear();
        repository->ValidateSchema();
        auto catalog = std::make_shared<ModernRealmCatalog const>(repository->LoadRealmCatalog());

        LocalLoginService login(
            [repository](std::string_view name) { return repository->AccountByLogin(name); },
            [repository](std::uint64_t id) { return repository->AccountActive(id); },
            std::chrono::seconds(60), 256, repository);
        LocalLoginHttp router(login, options.Origin, [repository](std::uint64_t id)
        {
            std::vector<LocalGameAccount> result;
            for (auto const& account : repository->GameAccounts(id))
                result.push_back({ account.DisplayName, account.Expansion });
            return result;
        });
        ModernServer server(tls, repository, login, router, options, std::move(catalog));
        return server.Run();
    }
    catch (...)
    {
        std::cerr << "Modern bnetserver startup or runtime failed; verify configuration, TLS and database schema.\n";
        return 1;
    }
}
