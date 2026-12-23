#include "login.hpp"
#include <cstdio>
#include "cernere_client.hpp"
#include "portus/crypto.hpp"
#include "portus/http_cookie.hpp"
#include "portus/util.hpp"
#include "routes.hpp"
#include "sign_in.hpp"

namespace actio::access {
namespace {
using portus::Json;
constexpr const char* loginCookie = "actio_login";
constexpr const char* callbackPath = "/login/callback";
constexpr int exchangeTimeoutMs = 10'000;
constexpr std::size_t longestCode = 512;

std::string randomText() { return portus::base64url_encode(portus::random_bytes(32)); }

// Why a login ended without a person. /login has one sentence for each and shows nothing else.
struct LoginFailure { const char* reason; };
constexpr LoginFailure notConfigured{"settings"}, expired{"expired"}, refused{"refused"}, unreachable{"unavailable"}, broken{"error"};

portus::Reply goTo(std::string address, std::string cookie = {}) {
    portus::Reply reply{303, "", {{"Location", std::move(address)}, {"Cache-Control", "no-store"}}};
    if (!cookie.empty()) reply.headers.emplace_back("Set-Cookie", std::move(cookie));
    return reply;
}

portus::Reply failed(LoginFailure failure, std::string cookie = {}) {
    return goTo("/login?failed=" + std::string(failure.reason), std::move(cookie));
}

portus::SetCookieOptions loginCookieOptions(const Deployment& deployment) {
    portus::SetCookieOptions options;
    options.max_age = PendingLogins::lifetimeMs / 1000;
    options.path = "/login";
    options.http_only = true;
    options.secure = deployment.production || deployment.loginOrigin.starts_with("https://");
    // Lax, because Cernere's page is another site and the way back is a plain visit.
    options.same_site = portus::CookieSameSite::lax;
    return options;
}

portus::Reply begin(HttpCall& call, AccessState& state) {
    const auto& deployment = state.deployment;
    const auto client = call.services.setting("CERNERE_PROJECT_CLIENT_ID");
    if (!deployment.loginEnabled() || deployment.loginOrigin.empty() || client.empty()) return failed(notConfigured);
    const auto login = state.logins.start(portus::now_ms());
    // The way back comes from this deployment's settings, never from the request.
    return goTo(deployment.loginBase + "/composite/login?client_id=" + portus::percent_encode_component(client)
                    + "&redirect_uri=" + portus::percent_encode_component(deployment.loginOrigin + callbackPath)
                    + "&code_challenge=" + login.challenge + "&state=" + login.state,
                portus::set_cookie_header(loginCookie, login.browser, loginCookieOptions(deployment)));
}

// Who the code stands for. Cernere gives it only to this project, and only with the verifier.
Json redeem(Services& services, const std::string& cernereUrl, const std::string& code, const std::string& verifier) {
    portus::FetchRequest request;
    request.method = "POST";
    try {
        request.headers = {{"Accept", "application/json"}, {"Content-Type", "application/json"},
                           {"Authorization", "Bearer " + projectToken(services, cernereUrl)}};
    } catch (const CernereError&) {
        std::fprintf(stderr, "[login] Cernere did not accept this project's own login\n");
        throw unreachable;
    }
    request.body = Json::object({{"code", code}, {"code_verifier", verifier}}).dump();
    request.timeout_ms = exchangeTimeoutMs;
    portus::FetchResponse response;
    try {
        response = services.fetch(cernereUrl + "/api/auth/exchange", request);
    } catch (const portus::FetchError&) {
        std::fprintf(stderr, "[login] Cernere did not answer the exchange\n");
        throw unreachable;
    }
    if (!response.ok()) {
        std::fprintf(stderr, "[login] Cernere refused the exchange: %d\n", response.status);
        throw response.status >= 500 ? unreachable : refused;
    }
    try {
        auto user = Json::parse(response.body).at("user");
        if (isUserId(user.at("id").as_string())) return user;
    } catch (const portus::JsonError&) {
        // An answer that names no user signs nobody in.
    }
    std::fprintf(stderr, "[login] Cernere's answer names no user\n");
    throw refused;
}

portus::Reply finish(HttpCall& call, AccessState& state) {
    const auto& deployment = state.deployment;
    auto options = loginCookieOptions(deployment);
    options.max_age.reset();
    const auto forget = portus::delete_cookie_header(loginCookie, options);
    try {
        const auto verifier = state.logins.finish(call.request.query_first("state").value_or(""),
            portus::get_cookie(call.request.headers, loginCookie).value_or(""), portus::now_ms());
        if (!verifier) throw expired;
        const auto code = call.request.query_first("code").value_or("");
        if (code.empty() || code.size() > longestCode || !portus::utf8_valid(code)) throw refused;
        const auto user = redeem(call.services, deployment.cernereUrl, code, *verifier);
        auto reply = goTo("/", forget);
        reply.headers.emplace_back("Set-Cookie", signIn(call, state, user));
        return reply;
    } catch (const LoginFailure& failure) {
        return failed(failure, forget);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[login] could not finish: %s\n", error.what());
        return failed(broken, forget);
    }
}
}

PendingLogins::Started PendingLogins::start(std::int64_t nowMs) {
    const auto verifier = randomText();
    Started started{randomText(), randomText(), portus::base64url_encode(portus::sha256(verifier))};
    const std::lock_guard lock(mutex_);
    while (!order_.empty()) {
        const auto oldest = logins_.find(order_.front());
        if (oldest != logins_.end()) {
            if (oldest->second.until > nowMs && order_.size() < capacity) break;
            logins_.erase(oldest);
        }
        order_.pop_front();
    }
    logins_.emplace(started.state, Login{started.browser, verifier, nowMs + lifetimeMs});
    order_.push_back(started.state);
    return started;
}

std::optional<std::string> PendingLogins::finish(const std::string& state, const std::string& browser, std::int64_t nowMs) {
    const std::lock_guard lock(mutex_);
    const auto found = logins_.find(state);
    if (found == logins_.end()) return std::nullopt;
    const auto login = std::move(found->second);
    logins_.erase(found);
    if (login.until <= nowMs || !portus::constant_time_equal(login.browser, browser)) return std::nullopt;
    return login.verifier;
}

void addLoginRoutes(Area& area, const std::shared_ptr<AccessState>& state) {
    area.route("GET", "/login/start", Guard::open(), [state](HttpCall& call) { return begin(call, *state); });
    area.route("GET", callbackPath, Guard::open(), [state](HttpCall& call) { return finish(call, *state); }, cernereRoute);
}
}
