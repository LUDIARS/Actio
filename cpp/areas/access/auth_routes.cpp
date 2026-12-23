// Signing in through Cernere (src/auth/routes.ts compositeAuthRoutes, src/auth/composite.ts).
#include "portus/http_cookie.hpp"
#include "portus/util.hpp"
#include "routes.hpp"
#include "sign_in.hpp"

namespace actio::access {
namespace {
using portus::Json;
constexpr const char* tokenCookie = "actio_token";
constexpr std::int64_t cookieSeconds = 3600;
constexpr std::int64_t tokenSeconds = 900;
constexpr int exchangeTimeoutMs = 10'000;

void requireLogin(const AccessState& state) {
    if (!state.deployment.loginEnabled()) throw HttpReject(503, "Cernere Composite is not configured");
}

Json exchangeCode(const Services& services, const std::string& cernereUrl, const std::string& code) {
    portus::FetchRequest request;
    request.method = "POST";
    request.headers = {{"Accept", "*/*"}, {"Content-Type", "application/json"}};
    request.body = Json::object({{"code", code}}).dump();
    request.timeout_ms = exchangeTimeoutMs;
    portus::FetchResponse response;
    try {
        response = services.fetch(cernereUrl + "/api/auth/exchange", request);
    } catch (const portus::FetchError&) {
        throw HttpReject(401, "fetch failed");
    }
    if (!response.ok())
        throw HttpReject(401, "Cernere exchange failed: " + std::to_string(response.status) + ' ' + response.body);
    try {
        auto user = Json::parse(response.body).at("user");
        if (isUserId(user.at("id").as_string())) return user;
    } catch (const portus::JsonError&) {
        // An answer that names no user signs nobody in.
    }
    throw HttpReject(401, "Exchange failed");
}

std::string issueToken(const Json& user, const std::string& secret) {
    auto claims = pick(user, {{"sub", "id"}, {"name", "displayName"}, {"email", "email"}, {"role", "role"}});
    const auto now = portus::now_ms() / 1000;
    claims.set("iat", now);
    claims.set("exp", now + tokenSeconds);
    claims.set("iss", "actio");
    return signServiceToken(claims, secret);
}

// The row other tables reference. Names, addresses and roles stay in Cernere.
void provisionUser(HttpCall& call, const std::string& id) {
    call.db().query({"INSERT INTO users (id, created_at, updated_at) VALUES ($1, statement_timestamp() AT TIME ZONE 'UTC', "
                     "statement_timestamp() AT TIME ZONE 'UTC') ON CONFLICT (id) DO NOTHING", {id}, 0}, call.deadline);
}

portus::Reply exchange(HttpCall& call, AccessState& state) {
    requireLogin(state);
    const auto& code = call.body().at("authCode").as_string();
    if (code.empty()) throw HttpReject(400, "authCode is required");
    const auto user = exchangeCode(call.services, state.deployment.cernereUrl, code);
    auto reply = privateJson(Json::object({{"user", user}}));
    reply.headers.emplace_back("Set-Cookie", signIn(call, state, user));
    return reply;
}

portus::Reply logOut(HttpCall& call, AccessState& state) {
    if (const auto token = portus::get_cookie(call.request.headers, tokenCookie)) {
        // Unverified on purpose: it only drops a cached name, which the next request fetches again.
        if (const auto jwt = parseJwt(*token)) state.sessions.forget(jwt->claims.at("sub").as_string());
    }
    auto reply = privateJson(Json::object({{"ok", true}}));
    reply.headers.emplace_back("Set-Cookie", portus::delete_cookie_header(tokenCookie));
    return reply;
}
}

bool isUserId(const std::string& id) { return !id.empty() && !id.contains('\0'); }

std::string signIn(HttpCall& call, AccessState& state, const Json& user) {
    const auto& id = user.at("id").as_string();
    provisionUser(call, id);
    const auto& role = user.at("role").as_string();
    state.sessions.save({id, user.at("displayName").as_string(), user.at("email").as_string(),
                         role.empty() ? "general" : role});
    portus::SetCookieOptions options;
    options.max_age = cookieSeconds;
    options.http_only = true;
    options.secure = state.deployment.production;
    options.same_site = portus::CookieSameSite::lax;
    return portus::set_cookie_header(tokenCookie, issueToken(user, state.deployment.jwtSecret), options);
}

void addAuthRoutes(Area& area, const std::shared_ptr<AccessState>& state) {
    area.route("GET", "/api/auth/login-url", Guard::open(), [state](HttpCall& call) {
        requireLogin(*state);
        const auto origin = call.request.query_first("origin").value_or("");
        if (origin.empty()) throw HttpReject(400, "origin query parameter is required");
        return privateJson(Json::object({{"url", state->deployment.loginBase + "/composite/login?origin="
                                                     + portus::percent_encode_component(origin)}}));
    });
    area.route("POST", "/api/auth/exchange", Guard::open(),
        [state](HttpCall& call) { return exchange(call, *state); }, cernereRoute);
    area.route("POST", "/api/auth/logout", Guard::open(), [state](HttpCall& call) { return logOut(call, *state); });
    // The browser cannot read the HttpOnly cookie, so it asks for the token to put into the WebSocket address.
    area.route("GET", "/api/auth/ws-token", Guard::open(), [](HttpCall& call) {
        // The empty token is no credential: the upgrade checks the way in by itself.
        if (call.principal.localOwner()) return privateJson(Json::object({{"token", ""}, {"localMode", true}}));
        const auto token = portus::get_cookie(call.request.headers, tokenCookie).value_or("");
        if (token.empty()) throw HttpReject(401, "Not authenticated");
        return privateJson(Json::object({{"token", token}}));
    });
}
}
