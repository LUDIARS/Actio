// Domain: identity-access
// Signing in within one window, over a stand-in for Cernere that checks what the real one checks.
#include <cstdio>
#include "fixture.hpp"
#include "login.hpp"
#include "portus/crypto.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "tokens.hpp"
#include "vectors.hpp"

namespace {
using portus::Json;
namespace access = actio::access;

struct Pool final : portus::DbPool {
    std::vector<std::string> people;
    bool down = false;
    struct Connection final : portus::DbConnection {
        explicit Connection(Pool& pool) : pool(pool) {}
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult&) override {
            if (pool.down) throw std::runtime_error("the database is away");
            pool.people.emplace_back(query.params.at(0).value_or("NULL"));
        }
        Pool& pool;
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(*this); }
};

portus::FetchResponse answer(int status, std::string body) {
    portus::FetchResponse response;
    response.status = status;
    response.body = std::move(body);
    return response;
}

std::string query(const std::string& address, std::string_view name) { return portus::first_query_value(address, name).value_or(""); }

std::string setCookie(const portus::Reply& reply, std::string_view name) {
    for (const auto& [key, value] : reply.headers)
        if (key == "Set-Cookie" && value.starts_with(std::string(name) + '=')) return value;
    return {};
}
std::string valueOf(const std::string& cookie) { return cookie.substr(cookie.find('=') + 1, cookie.find(';') - cookie.find('=') - 1); }

struct Actio : AppFixture {
    std::shared_ptr<Pool> pool = std::make_shared<Pool>();
    // Cernere: the one code it gave out, and what it answers.
    std::string challenge, code;
    const char* host = "evil.example.test";
    int loginStatus = 200, exchangeStatus = 200, exchanges = 0;
    bool away = false;
    std::string user = R"({"id":"user-1","displayName":"人","email":null,"role":"admin"})";

    explicit Actio(std::map<std::string, std::string> more = {}, bool localMode = false) {
        settings = {{"JWT_SECRET", vectors::hmacKey()}, {"CERNERE_URL", "http://cernere.test"},
                    {"CERNERE_FRONTEND_URL", "https://login.example.test/"}, {"CERNERE_PROJECT_CLIENT_ID", "actio id"},
                    {"CERNERE_PROJECT_CLIENT_SECRET", "fixture-only"}, {"ACTIO_PUBLIC_URL", "https://actio.example.test/"}};
        for (auto& [key, value] : more) settings[key] = value;
        start(localMode, pool);
        services->fetch = [this](const std::string& url, const portus::FetchRequest& request) { return cernere(url, request); };
    }

    portus::FetchResponse cernere(const std::string& url, const portus::FetchRequest& request) {
        if (away) throw portus::FetchError("unreachable");
        const auto body = Json::parse(request.body);
        if (url == "http://cernere.test/api/auth/login") {
            require(body.at("client_id") == "actio id" && body.at("client_secret") == "fixture-only", "project login differs");
            return answer(loginStatus, loginStatus == 200 ? R"({"accessToken":"project token"})" : "SECRET-REASON");
        }
        require(url == "http://cernere.test/api/auth/exchange", "an unexpected address was called");
        ++exchanges;
        std::string bearer;
        for (const auto& [name, value] : request.headers) if (name == "Authorization") bearer = value;
        const auto& verifier = body.at("code_verifier").as_string();
        const bool fits = bearer == "Bearer project token" && !code.empty() && body.at("code") == Json(code)
            && verifier.size() == 43 && portus::base64url_encode(portus::sha256(verifier)) == challenge;
        code.clear();  // Cernere spends the code on the first attempt too.
        if (exchangeStatus != 200) return answer(exchangeStatus, "SECRET-REASON");
        return fits ? answer(200, "{\"projectToken\":\"never kept\",\"user\":" + user + '}') : answer(401, "SECRET-REASON");
    }

    portus::Reply visit(const std::string& target, const std::string& cookies = {}, portus::HeaderList headers = {}) {
        if (!cookies.empty()) headers.emplace_back("Cookie", cookies);
        return send(app, makeRequest("GET", target, "127.0.0.1", host, headers));
    }

    struct Attempt { std::string address, cookie, back; };
    // The reader presses the button and signs in at Cernere.
    Attempt begin(const std::string& target = "/login/start") {
        const auto reply = visit(target);
        require(reply.status == 303 && reply.body.empty() && header(reply, "Cache-Control") == "no-store", "the login did not start");
        Attempt attempt{header(reply, "Location"), setCookie(reply, "actio_login"), {}};
        challenge = query(attempt.address, "code_challenge");
        code = "one time+code/";
        attempt.back = "/login/callback?code=" + portus::percent_encode_component(code) + "&state=" + query(attempt.address, "state");
        return attempt;
    }
    static std::string jar(const Attempt& attempt) { return "actio_login=" + valueOf(attempt.cookie); }
};

void refuses(const portus::Reply& reply, const std::string& reason) {
    require(reply.status == 303 && header(reply, "Location") == "/login?failed=" + reason && reply.body.empty(), ("not " + reason).c_str());
    require(setCookie(reply, "actio_token").empty(), "a failed login signed somebody in");
    for (const auto& [name, value] : reply.headers) require(!value.contains("SECRET-REASON"), "Cernere's reason was shown");
}

void checkPending() {
    access::PendingLogins logins;
    const auto one = logins.start(1000), two = logins.start(1000);
    require(one.state != two.state && one.browser != two.browser && one.challenge != two.challenge && one.state != one.browser
        && one.state.size() == 43 && one.challenge.size() == 43, "the values are not fresh");
    const auto verifier = logins.finish(one.state, one.browser, 1001);
    require(verifier && portus::base64url_encode(portus::sha256(*verifier)) == one.challenge, "the verifier does not fit");
    require(!logins.finish(one.state, one.browser, 1002), "a state worked twice");
    require(!logins.finish(two.state, one.browser, 1002) && !logins.finish(two.state, two.browser, 1002), "another browser kept the login alive");
    const auto late = logins.start(1000);
    require(!logins.finish(late.state, late.browser, 1000 + access::PendingLogins::lifetimeMs), "a login outlived its time");
    require(!logins.finish("", "", 1000), "an empty state was known");
    const auto first = logins.start(5000);
    access::PendingLogins::Started last;
    for (std::size_t i = 0; i < access::PendingLogins::capacity; ++i) last = logins.start(5000);
    require(!logins.finish(first.state, first.browser, 5001) && logins.finish(last.state, last.browser, 5001), "the limit differs");
}

void checkStart() {
    Actio actio;
    // Neither the Host, a header nor the address can choose where Cernere sends the browser.
    const auto attempt = actio.begin("/login/start?redirect_uri=https%3A%2F%2Fevil.example.test&state=mine&origin=https%3A%2F%2Fevil.example.test");
    require(attempt.address.starts_with("https://login.example.test/composite/login?client_id=actio%20id&redirect_uri="
        "https%3A%2F%2Factio.example.test%2Flogin%2Fcallback&code_challenge=") && !attempt.address.contains("evil")
        && !attempt.address.contains("mine"), "the address differs");
    require(query(attempt.address, "state").size() == 43, "the state differs");
    require(attempt.cookie.ends_with("; Max-Age=600; Path=/login; HttpOnly; Secure; SameSite=Lax"), "the cookie differs");
    require(!attempt.address.contains(valueOf(attempt.cookie)), "the browser's key left Actio");
    const auto forwarded = actio.visit("/login/start", {}, {{"X-Forwarded-Host", "evil.example.test"}, {"Origin", "https://evil.example.test"}});
    require(!header(forwarded, "Location").contains("evil"), "a header chose the way back");

    Actio tunnel({{"ACTIO_CLOUDFLARE_ENABLED", "1"}, {"ACTIO_CF_ACCESS_TEAM_DOMAIN", "team.cloudflareaccess.com"},
                  {"ACTIO_CF_PUBLIC_ORIGIN", "https://tunnel.example.test"}, {"ACTIO_TUNNEL_AUTH", "cernere"}, {"ACTIO_PUBLIC_URL", ""}, {"ACTIO_PORT", "17880"}}, true);
    tunnel.host = "tunnel.example.test";
    require(query(tunnel.begin().address, "redirect_uri") == "https://tunnel.example.test/login/callback", "the tunnel's way back differs");
    Actio plain({{"ACTIO_PUBLIC_URL", ""}, {"ACTIO_PORT", "17880"}});
    const auto local = plain.begin();
    require(query(local.address, "redirect_uri") == "http://localhost:17880/login/callback" && !local.cookie.contains("Secure"), "the local way back differs");

    for (const auto& missing : {std::pair("CERNERE_URL", ""), std::pair("JWT_SECRET", ""), std::pair("CERNERE_PROJECT_CLIENT_ID", ""),
                                std::pair("ACTIO_PUBLIC_URL", "javascript:alert(1)")}) {
        Actio closed({missing});
        const auto reply = closed.visit("/login/start");
        refuses(reply, "settings");
        require(setCookie(reply, "actio_login").empty(), "a login that cannot work left a cookie");
    }
}

void checkFinish() {
    Actio actio;
    const auto attempt = actio.begin();
    const auto reply = actio.visit(attempt.back, Actio::jar(attempt));
    require(reply.status == 303 && header(reply, "Location") == "/" && header(reply, "Cache-Control") == "no-store" && reply.body.empty(), "the login did not end at /");
    const auto claims = access::verifyServiceToken(valueOf(setCookie(reply, "actio_token")), vectors::hmacKey(), portus::now_ms() / 1000);
    require(claims.at("sub") == "user-1" && claims.at("role") == "admin" && claims.at("name") == "人", "somebody else signed in");
    require(setCookie(reply, "actio_token").ends_with("; Path=/; HttpOnly; SameSite=Lax"), "the token cookie differs");
    require(setCookie(reply, "actio_login") == "actio_login=; Max-Age=0; Path=/login; HttpOnly; Secure; SameSite=Lax", "the login cookie stayed");
    require(actio.pool->people == std::vector<std::string>{"user-1"}, "the person was not recorded once");
    // The same address again, as with the browser's Back button: refused without asking Cernere.
    refuses(actio.visit(attempt.back, Actio::jar(attempt)), "expired");
    require(actio.exchanges == 1, "a used state reached Cernere");
}

void checkRefusals() {
    Actio actio;
    const auto attempt = actio.begin();
    // Another browser, a missing cookie, a changed or missing state: an address somebody was tricked into opening.
    const auto other = actio.begin();
    refuses(actio.visit(attempt.back, Actio::jar(other)), "expired");
    refuses(actio.visit(attempt.back, Actio::jar(attempt)), "expired");
    refuses(actio.visit(other.back), "expired");
    const auto third = actio.begin();
    refuses(actio.visit(third.back + "x", Actio::jar(third)), "expired");
    refuses(actio.visit("/login/callback?code=one", Actio::jar(third)), "expired");
    refuses(actio.visit("/login/callback"), "expired");
    require(actio.exchanges == 0, "an unknown login reached Cernere");
    const auto state = "&state=" + query(third.address, "state");
    refuses(actio.visit("/login/callback?error=access_denied" + state, Actio::jar(third)), "refused");
    const auto endless = actio.begin();
    refuses(actio.visit("/login/callback?code=" + std::string(513, 'a') + "&state=" + query(endless.address, "state"), Actio::jar(endless)), "refused");
    require(actio.exchanges == 0, "a login without a code reached Cernere");
    const auto wrong = actio.begin();
    refuses(actio.visit("/login/callback?code=other&state=" + query(wrong.address, "state"), Actio::jar(wrong)), "refused");

    const auto fails = [&](const std::string& reason) {
        const auto again = actio.begin();
        refuses(actio.visit(again.back, Actio::jar(again)), reason);
    };
    actio.exchangeStatus = 403;
    fails("refused");
    actio.exchangeStatus = 503;
    fails("unavailable");
    actio.exchangeStatus = 200;
    for (const auto* nobody : {"null", "{}", R"({"id":""})", R"({"id":7})", R"({"id":"a\u0000b"})"}) {
        actio.user = nobody;
        fails("refused");
    }
    actio.user = R"({"id":"user-1"})";
    actio.loginStatus = 401;
    fails("unavailable");
    actio.loginStatus = 200;
    actio.away = true;
    fails("unavailable");
    actio.away = false;
    require(actio.pool->people.empty(), "a refused login was recorded");
    actio.pool->down = true;
    fails("error");
    actio.pool->down = false;
    const auto good = actio.begin();
    require(header(actio.visit(good.back, Actio::jar(good)), "Location") == "/", "a later login fails too");
}
}

int main() try {
    checkPending();
    checkStart();
    checkFinish();
    checkRefusals();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
