#include "envelope.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <regex>
#include "actio/local_access.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:887f7087 */
#include "contracts/failure_reply_contract.hpp" /* augur-inject:contract-predicate:47979171 */
#include "contracts/preflight_reply_contract.hpp" /* augur-inject:contract-predicate:8ca166f6 */
#include "contracts/parse_acting_for_contract.hpp" /* augur-inject:contract-predicate:eb6872f6 */

namespace actio::platform {
namespace {
using portus::Json;
using portus::Next;
using portus::Reply;
using portus::RequestContext;

constexpr const char* internal_error = "Internal server error";

Reply errorReply(int status, const char* message) {
    return portus::json(Json::object({{"error", message}}), status);
}

std::string* findHeader(Reply& reply, std::string_view lowerName) {
    for (auto& [name, value] : reply.headers) {
        if (portus::to_lower(name) == lowerName) return &value;
    }
    return nullptr;
}

void setHeader(Reply& reply, const char* name, std::string value) {
    if (auto* present = findHeader(reply, portus::to_lower(name))) *present = std::move(value);
    else reply.headers.emplace_back(name, std::move(value));
}

void appendVary(Reply& reply, const std::string& token) {
    if (auto* present = findHeader(reply, "vary")) *present += ", " + token;
    else reply.headers.emplace_back("Vary", token);
}

// Same exemption as isPublicReadRequest in src/auth/local-mode-policy.ts.
bool isPublicRead(const std::string& method, const std::string& path) {
    return (method == "GET" || method == "HEAD") && path == "/api/public/issues";
}

bool under(std::string_view path, std::string_view prefix) {
    return path.starts_with(prefix) && (path.size() == prefix.size() || path[prefix.size()] == '/');
}

// Hono turns a throw into an answer at the layer that threw, so the layers outside still add their headers.
Reply answered(const RequestContext& request, const Next& next, bool production) {
    try {
        return next();
    } catch (...) {
        const auto failure = std::current_exception();
        try {
            std::rethrow_exception(failure);
        } catch (const std::exception& error) {
            std::fprintf(stderr, "[server] unhandled: %s %s: %s\n", request.method.c_str(), request.path.c_str(), error.what());
        } catch (...) {
            std::fprintf(stderr, "[server] unhandled: %s %s\n", request.method.c_str(), request.path.c_str());
        }
        return failureReply(failure, production);
    }
}

// The answers Portus builds without running the middlewares.
portus::HeadReplyBuilder outsidePipeline(EnvelopePolicy policy, std::function<Reply()> build) {
    return [policy = std::move(policy), build = std::move(build)](const portus::RequestHead& head) {
        const auto path = head.target.substr(0, head.target.find('?'));
        auto reply = build();
        addSecurityHeaders(policy, isPublicRead(head.method, path), reply);
        addCorsHeaders(policy, head.headers.get("origin"), reply);
        std::printf("%s\n", accessLine(portus::iso_time(portus::now_ms()), head.method, path, reply.status, 0, {}).c_str());
        std::fflush(stdout);
        return reply;
    };
}
}

EnvelopePolicy readEnvelopePolicy(const Services& services) {
    EnvelopePolicy policy;
    policy.origin = services.setting("CORS_ORIGIN");
    if (policy.origin.empty()) policy.origin = services.setting("FRONTEND_URL");
    if (policy.origin.empty()) policy.origin = "http://localhost:8080";
    policy.production = services.setting("NODE_ENV") == "production";
    policy.localMode = services.localMode;
    return policy;
}

Reply failureReply(const std::exception_ptr& failure, bool production) { return ::augur::invoke_observed(::augur::ContractSpec{"C-120", "2ec2693e", "areas/platform/envelope.cpp:91"}, actio::contracts::failure_reply_contract, [&]() -> Reply { /* augur-inject:contract-wrap:2ec2693e */
    auto body = Json::object({{"error", internal_error}});
    try {
        std::rethrow_exception(failure);
    } catch (const HttpReject& rejected) {
        return portus::json(rejected.body, rejected.status);
    } catch (const WriteError& invalid) {
        return errorReply(invalid.status, invalid.what());
    } catch (const portus::JsonError&) {
        // Node answers any uncaught SyntaxError this way: broken input, not a server failure.
        return errorReply(400, "invalid_json");
    } catch (const portus::DbTimeout&) {
        return errorReply(503, "Database unavailable");
    } catch (const portus::DbDisconnected&) {
        return errorReply(503, "Database unavailable");
    } catch (const std::exception& error) {
        if (!production) body.set("message", error.what());
    } catch (...) {
        // Nothing to describe.
    }
    return portus::json(body, 500);
}, failure, production); /* augur-inject:contract-end:2ec2693e */ }

Reply notFoundReply() { return portus::text("404 Not Found", 404); }

void addCorsHeaders(const EnvelopePolicy& policy, const std::string& origin, Reply& reply) {
    if (policy.origin == "*") {
        setHeader(reply, "Access-Control-Allow-Origin", "*");
    } else {
        if (origin == policy.origin) setHeader(reply, "Access-Control-Allow-Origin", origin);
        appendVary(reply, "Origin");
    }
    setHeader(reply, "Access-Control-Allow-Credentials", "true");
}

Reply preflightReply(const EnvelopePolicy& policy, const portus::Headers& request) { return ::augur::invoke_observed(::augur::ContractSpec{"C-121", "e83deb96", "areas/platform/envelope.cpp:126"}, actio::contracts::preflight_reply_contract, [&]() -> Reply { /* augur-inject:contract-wrap:e83deb96 */
    Reply reply(204);
    addCorsHeaders(policy, request.get("origin"), reply);
    setHeader(reply, "Access-Control-Allow-Methods", "GET,HEAD,PUT,POST,DELETE,PATCH");
    const auto requested = request.combined("access-control-request-headers");
    if (requested && !requested->empty()) {
        std::string allowed;
        for (const auto& name : portus::split(*requested, ',')) {
            if (!allowed.empty()) allowed += ',';
            allowed += portus::trim(name);
        }
        setHeader(reply, "Access-Control-Allow-Headers", std::move(allowed));
        appendVary(reply, "Access-Control-Request-Headers");
    }
    return reply;
}, policy, request); /* augur-inject:contract-end:e83deb96 */ }

void addSecurityHeaders(const EnvelopePolicy& policy, bool publicRead, Reply& reply) {
    static constexpr std::array<std::pair<const char*, const char*>, 6> fixed{{
        {"X-Content-Type-Options", "nosniff"},
        {"X-Frame-Options", "DENY"},
        {"X-XSS-Protection", "1; mode=block"},
        {"Referrer-Policy", "strict-origin-when-cross-origin"},
        {"X-Permitted-Cross-Domain-Policies", "none"},
        {"Content-Security-Policy",
         "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: https:; "
         "connect-src 'self'; font-src 'self'; object-src 'none'; frame-ancestors 'none'; base-uri 'self'; "
         "form-action 'self'"},
    }};
    for (const auto& [name, value] : fixed) setHeader(reply, name, value);
    if (policy.production) setHeader(reply, "Strict-Transport-Security", "max-age=31536000; includeSubDomains");
    // Node's boundary sets this before the handler, so a handler's own value stays.
    if (policy.localMode && !publicRead && !findHeader(reply, "cache-control"))
        reply.headers.emplace_back("Cache-Control", "no-store");
}

std::string accessLine(const std::string& at, const std::string& method, const std::string& path, int status,
                       std::int64_t durationMs, const std::string& user) {
    auto entry = Json::object({{"ts", at}, {"method", method}, {"path", path}, {"status", status},
                               {"durationMs", durationMs}});
    if (!user.empty()) entry.set("userId", user);
    const char* tag = status >= 500 ? "[http-error] " : status >= 400 ? "[http-warn] " : "[http] ";
    return tag + entry.dump();
}

std::optional<std::string> parseActingFor(const std::string& value) { return ::augur::invoke_observed(::augur::ContractSpec{"C-122", "f0ea374b", "areas/platform/envelope.cpp:171", 0.01}, actio::contracts::parse_acting_for_contract, [&]() -> std::optional<std::string> { /* augur-inject:contract-wrap:f0ea374b */
    static const std::regex pattern("(discord|slack):[A-Za-z0-9_-]{1,64}");
    const std::string claim(portus::trim(value));
    // The length check keeps std::regex away from oversized input.
    if (claim.size() > 72 || !std::regex_match(claim, pattern)) return std::nullopt;
    return claim;
}, value); /* augur-inject:contract-end:f0ea374b */ }

bool recordsActingFor(const std::string& method, const std::string& path) {
    static constexpr std::array writes{"POST", "PUT", "PATCH", "DELETE"};
    if (std::ranges::find(writes, method) == writes.end() || !under(path, "/api")) return false;
    // Node mounts these before the middleware, so their answers never reach it.
    if (under(path, "/api/setup") || under(path, "/api/public/issues") || under(path, "/api/chat/commands")) return false;
    return !(method == "POST" && (path == "/api/auth/exchange" || path == "/api/auth/logout"));
}

void addEnvelope(Area& area) {
    const auto services = area.sharedServices();
    const auto policy = readEnvelopePolicy(*services);

    area.middleware(100, [](RequestContext& request, const Next& next) {
        // Portus writes its own X-Request-Id over any other value today (NOTES.md), so the caller's id only
        // reaches the handlers until the server can echo it.
        const auto incoming = request.headers.get("x-request-id");
        const auto id = incoming.empty() ? request.req_id : incoming;
        request.state.set("requestId", id);
        auto reply = next();
        setHeader(reply, "X-Request-Id", id);
        return reply;
    });
    area.middleware(200, [production = policy.production](RequestContext& request, const Next& next) {
        const auto started = std::chrono::steady_clock::now();
        auto reply = answered(request, next, production);
        const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
        std::printf("%s\n", accessLine(portus::iso_time(portus::now_ms()), request.method, request.path, reply.status,
                                      spent.count(), request.state.at("userId").as_string()).c_str());
        std::fflush(stdout);
        return reply;
    });
    area.middleware(300, [policy, services](RequestContext& request, const Next& next) {
        if (request.method == "OPTIONS") {
            // Node's local boundary stands outside cors(), so a refused caller gets no preflight answer.
            try {
                services->identity->resolve(request);
            } catch (const HttpReject& refused) {
                return portus::json(refused.body, refused.status, {{"Cache-Control", "no-store"}});
            }
            auto reply = preflightReply(policy, request.headers);
            if (policy.localMode) setHeader(reply, "Cache-Control", "no-store");
            return reply;
        }
        auto reply = next();
        addCorsHeaders(policy, request.headers.get("origin"), reply);
        return reply;
    });
    area.middleware(400, [policy](RequestContext& request, const Next& next) {
        auto reply = answered(request, next, policy.production);
        addSecurityHeaders(policy, isPublicRead(request.method, request.path), reply);
        return reply;
    });
    area.middleware(600, [policy, services](RequestContext& request, const Next& next) {
        auto reply = answered(request, next, policy.production);
        if (!services->localMode || !recordsActingFor(request.method, request.path)) return reply;
        const auto claim = parseActingFor(request.headers.combined("x-actio-acting-for").value_or(""));
        if (!claim || !allowsLocalOwner(request)) return reply;
        try {
            services->activity->write("actio-local", "Concordia", "cc:acting-for",
                request.method + ' ' + request.path + " status=" + std::to_string(reply.status) + " acting-for=" + *claim);
        } catch (const std::exception&) {
            // The log is a file. Failing to write it never changes the answer.
        }
        return reply;
    });

    // An address nobody registered still passes the boundary and the middlewares, as in Hono. These rows rank
    // last because every other row has a literal or a shorter parameter first.
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE", "OPTIONS"})
        area.route(method, "/{rest:*}", Guard::open(), [](HttpCall&) { return notFoundReply(); });

    area.configure([policy](portus::HttpServerOptions& options) {
        // Hono's defaults: /a and /a/ are different addresses, and HEAD runs the GET handler.
        options.routing.strict_paths = true;
        options.routing.head_uses_get = true;
        options.not_found = outsidePipeline(policy, notFoundReply);
        options.internal_error = outsidePipeline(policy, [] { return errorReply(500, internal_error); });
        options.body_too_large = outsidePipeline(policy, [] { return errorReply(413, "Request body is too large"); });
        // Node's bodyLimit throws into app.onError, which knows only SyntaxError: the caller sees a 500.
        const auto limited = outsidePipeline(policy, [production = policy.production] {
            auto body = Json::object({{"error", internal_error}});
            if (!production) body.set("message", "");
            return portus::json(body, 500);
        });
        for (auto& route : options.routes) {
            if (route.max_body_bytes && !route.body_too_large) route.body_too_large = limited;
        }
    });
}
}
