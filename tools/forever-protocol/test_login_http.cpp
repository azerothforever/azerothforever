/*
 * This file is part of the AzerothForever Project. See AUTHORS file for Copyright information.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "test_login_http_helpers.h"
#include <iostream>

using namespace TestLoginHttp;
using namespace std::chrono_literals;

int main()
{
    try
    {
        constexpr std::string_view Password = "SyntheticHttpOnly-NotARealAccount";
        LocalAccount account{ 101, "ALPHA@LOCAL", Srp2::Register(Srp2::UsernameDigest("ALPHA@LOCAL"), Password), true };
        LocalLoginService login([&](std::string_view name) -> std::optional<LocalAccount>
            { return name == account.Login ? std::optional<LocalAccount>(account) : std::nullopt; },
            [&](std::uint64_t id) { return id == account.Id && account.Enabled; });
        LocalLoginHttp::GameAccounts accounts = [&](std::uint64_t id)
        {
            Check(id == account.Id, "unauthorized account lookup");
            return std::vector<LocalGameAccount>{{ "SyntheticWoW1", 0 }};
        };
        LocalLoginHttp router(login, "https://localhost:8443", accounts);
        auto now = LoginTicketStore::Clock::now();
        auto handle = [&](Request const& request) { return router.Handle(request, "127.0.0.1", now); };

        auto form = ReadJson(handle(Get(LoginPath)));
        Check(String(form, "type") == "LOGIN_FORM" && String(form, "srp_url") == "https://localhost:8443/bnetserver/login/srp/" &&
            form.at("inputs").as_array().size() == 3, "login form shape differs");
        auto challenge = ReadChallenge(handle(Post(SrpPath, Form("alpha"))));
        auto proof = TestSrp2::Prove(challenge, Password);
        auto proofRequest = ProofRequest(challenge, "alpha", proof);
        auto response = handle(proofRequest);
        auto ticket = ReadTicket(response, proof.M2);
        Check(response[http::field::cache_control] == "no-store" &&
            response[http::field::set_cookie].find("Max-Age=0") != boost::beast::string_view::npos,
            "response cache/cookie policy missing");
        Check(!ReadJson(handle(proofRequest)).contains("login_ticket"), "HTTP proof replay accepted");
        auto list = ReadJson(handle(GameAccounts(ticket))).at("game_accounts").as_array();
        Check(list.size() == 1 && String(list[0].as_object(), "display_name") == "SyntheticWoW1", "account list differs");
        Check(login.ConsumeTicket(ticket, now) == 101 && handle(GameAccounts(ticket)).result() == http::status::unauthorized,
            "consumed ticket returned game accounts");

        auto plaintext = Form("alpha");
        plaintext.at("inputs").as_array().emplace_back(json::object{{"input_id", "password"}, {"value", "NotAllowed"}});
        Check(handle(Post(SrpPath, plaintext)).result() == http::status::bad_request, "password fallback accepted");
        auto duplicate = Form("alpha");
        duplicate.at("inputs").as_array().emplace_back(json::object{{"input_id", "account_name"}, {"value", "other"}});
        Check(handle(Post(SrpPath, duplicate)).result() == http::status::bad_request, "duplicate form field accepted");
        challenge = ReadChallenge(handle(Post(SrpPath, Form("alpha"))));
        proof = TestSrp2::Prove(challenge, Password);
        auto malformed = Form("alpha");
        malformed.at("inputs").as_array().emplace_back(json::object{{"input_id", "public_A"}, {"value", "GG"}});
        malformed.at("inputs").as_array().emplace_back(json::object{{"input_id", "client_evidence_M1"}, {"value", "0"}});
        Check(handle(Post(LoginPath, malformed, challenge.SessionId)).result() == http::status::bad_request,
            "invalid proof encoding accepted");
        Check(!ReadJson(handle(ProofRequest(challenge, "alpha", proof))).contains("login_ticket"),
            "malformed attempt did not discard challenge");
        auto dummy = ReadChallenge(handle(Post(SrpPath, Form("unknown"))));
        Check(!ReadJson(handle(ProofRequest(dummy, "unknown", TestSrp2::Prove(dummy, Password)))).contains("login_ticket"),
            "unknown account HTTP login accepted");
        Check(handle(Get("/bnetserver/unknown/")).result() == http::status::not_found &&
            handle(Get(SrpPath)).result() == http::status::method_not_allowed, "unknown path/method accepted");
        auto bad = Post(SrpPath, Form("alpha"));
        bad.body().assign(LocalLoginHttp::BodyLimit + 1, 'x');
        Check(handle(bad).result() == http::status::bad_request, "oversized body accepted");

        LocalLoginHttp limited(login, "https://localhost:8443", accounts, LoginHttpLimits{ 2, 1, 16, 60s });
        auto first = ReadChallenge(limited.Handle(Post(SrpPath, Form("alpha")), "127.0.0.1", now));
        auto limitedProof = ProofRequest(first, "alpha", TestSrp2::Prove(first, Password));
        Check(limited.Handle(limitedProof, "127.0.0.1", now).result() == http::status::too_many_requests,
            "account rate limit missing");
        auto spoofed = Get(LoginPath);
        spoofed.set("X-Forwarded-For", "1.2.3.4");
        Check(limited.Handle(spoofed, "127.0.0.1", now).result() == http::status::too_many_requests,
            "source rate limit trusts header");
        bool rejected = false;
        try { LocalLoginHttp invalid(login, "http://localhost", accounts); }
        catch (std::invalid_argument const&) { rejected = true; }
        Check(rejected, "insecure origin accepted");
        std::cout << "Login HTTP: referenced JSON, dynamic proof, protected ticket list, cookie, strict input, limits passed\n";
        return 0;
    }
    catch (std::exception const& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
