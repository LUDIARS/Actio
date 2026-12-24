// Domain: service-runtime
// The layers around every route: headers, request id, CORS, failure bodies, unknown addresses and acting-for.
#include <cstdio>
#include <exception>
#include "contracts/failure_reply_contract.hpp"
#include "contracts/parse_acting_for_contract.hpp"
#include "contracts/preflight_reply_contract.hpp"
#include "envelope.hpp"
#include "harness.hpp"
#include "write_input.hpp"

namespace actio { void register_platform(Area& area); }

namespace {
using namespace platform_test;
using actio::Guard;
using actio::HttpCall;

const std::string origin = "http://127.0.0.1:17881";

void sample(actio::Area& area) {
    area.route("GET", "/api/sample", Guard::user(), [](HttpCall&) { return actio::privateJson(Json::object({{"ok", true}})); });
    area.route("POST", "/api/sample", Guard::user(), [](HttpCall& call) { return actio::privateJson(call.body(), 201); });
    area.route("GET", "/api/sample/{id}", Guard::user(), [](HttpCall& call) { return portus::text(call.param("id")); });
    area.route("GET", "/api/fails", Guard::open(), [](HttpCall&) -> portus::Reply { throw std::runtime_error("broken part"); });
    area.route("GET", "/api/syntax", Guard::open(), [](HttpCall&) { return portus::json(Json::parse("{")); });
    area.route("GET", "/api/cached", Guard::open(), [](HttpCall&) {
        return portus::text("x", 200, {{"Cache-Control", "max-age=5"}, {"Vary", "Accept"}});
    });
    area.route("POST", "/api/small", Guard::open(), [](HttpCall&) { return portus::text("x"); }, {.maxBodyBytes = 10});
}

Client client(std::shared_ptr<actio::Services> services) {
    return Client(actio::assembleApp("test", std::move(services),
        {{"platform", actio::register_platform}, {"sample", sample}}));
}

void checkHeaders() {
    const auto local = client(services(true, {{"FRONTEND_URL", origin}}));
    const auto reply = local.send({.target = "/api/sample", .headers = {{"Origin", origin}, {"X-Request-Id", "from-caller"}}});
    require(reply.status == 200 && header(reply, "x-request-id") == "from-caller", "caller's request id lost");
    require(header(reply, "access-control-allow-origin") == origin && header(reply, "vary") == "Origin"
        && header(reply, "access-control-allow-credentials") == "true", "CORS headers differ");
    require(header(reply, "x-content-type-options") == "nosniff" && header(reply, "x-frame-options") == "DENY"
        && header(reply, "x-xss-protection") == "1; mode=block" && header(reply, "x-permitted-cross-domain-policies") == "none"
        && header(reply, "referrer-policy") == "strict-origin-when-cross-origin"
        && header(reply, "content-security-policy").starts_with("default-src 'self'")
        && header(reply, "strict-transport-security").empty(), "security headers differ");
    const auto plain = local.send({.target = "/api/sample", .headers = {{"Origin", "http://localhost:1"}, {"X-Request-Id", ""}}});
    require(header(plain, "access-control-allow-origin").empty() && header(plain, "access-control-allow-credentials") == "true"
        && header(plain, "x-request-id") == "generated", "another origin was allowed or the id is missing");
    // Routes migrated before the areas get the same headers.
    require(header(local.get("/api/health/live"), "x-frame-options") == "DENY"
        && header(local.get("/api/health/live"), "cache-control") == "no-store", "migrated route lacks the headers");
    const auto cached = local.get("/api/cached");
    require(header(cached, "cache-control") == "max-age=5" && header(cached, "vary") == "Accept, Origin", "handler headers lost");

    const auto production = client(services(false, {{"NODE_ENV", "production"}, {"CORS_ORIGIN", "*"}}));
    const auto open = production.get("/api/health/live");
    require(header(open, "strict-transport-security") == "max-age=31536000; includeSubDomains"
        && header(open, "access-control-allow-origin") == "*" && header(open, "vary").empty()
        && header(open, "cache-control").empty(), "production headers differ");
    require(actio::platform::readEnvelopePolicy(*services(false, {})).origin == "http://localhost:8080", "default origin differs");
}

void checkFailures() {
    const auto development = client(services(true, {}));
    const auto failed = development.get("/api/fails");
    require(failed.status == 500 && failed.body == R"({"error":"Internal server error","message":"broken part"})"
        && header(failed, "x-frame-options") == "DENY" && !header(failed, "x-request-id").empty(), "500 differs");
    require(client(services(true, {{"NODE_ENV", "production"}})).get("/api/fails").body == R"({"error":"Internal server error"})",
        "production showed the failure");
    require(development.get("/api/syntax").body == R"({"error":"invalid_json"})", "syntax error differs");
    const auto broken = development.send({.method = "POST", .target = "/api/sample", .body = "{"});
    require(broken.status == 400 && broken.body == R"({"error":"invalid_json"})", "broken body differs");

    const auto reject = [](auto failure) {
        try { throw failure; } catch (...) { return actio::platform::failureReply(std::current_exception(), true); }
    };
    require(reject(actio::HttpReject(418, "x")).status == 418 && reject(actio::WriteError("y", 409)).status == 409
        && reject(portus::DbTimeout("z")).status == 503 && reject(1).body == R"({"error":"Internal server error"})",
        "failure mapping differs");
}

void checkUnknownAddresses() {
    const auto local = client(services(true, {{"FRONTEND_URL", origin}}));
    for (const char* target : {"/nope", "/api/sample/", "/api//sample", "/api/%zz"}) {
        const auto reply = local.get(target);
        require(reply.status == 404 && reply.body == "404 Not Found" && header(reply, "x-frame-options") == "DENY",
            "unknown address differs");
    }
    require(local.send({.method = "PUT", .target = "/api/sample"}).status == 404, "unknown method differs");
    require(local.send({.method = "HEAD", .target = "/api/sample"}).status == 200, "HEAD does not run GET");
    const auto outside = local.send({.target = "/nope", .peer = "192.0.2.1"});
    require(outside.status == 403 && outside.body == R"({"error":"local_access_required"})", "the boundary came after the 404");

    const auto preflight = local.send({.method = "OPTIONS", .target = "/nope",
        .headers = {{"Origin", origin}, {"Access-Control-Request-Headers", "a , b"}}});
    require(preflight.status == 204 && preflight.body.empty() && header(preflight, "access-control-allow-headers") == "a,b"
        && header(preflight, "access-control-allow-methods") == "GET,HEAD,PUT,POST,DELETE,PATCH"
        && header(preflight, "vary") == "Origin, Access-Control-Request-Headers"
        && header(preflight, "x-frame-options").empty(), "preflight differs");
    require(local.send({.method = "OPTIONS", .target = "/nope", .peer = "192.0.2.1"}).status == 403, "refused caller got a preflight");

    const auto& options = local.app().options;
    portus::RequestHead head;
    head.method = "TRACE";
    head.target = "/nope?q";
    require(options.not_found(head).body == "404 Not Found" && header(options.not_found(head), "x-frame-options") == "DENY"
        && options.internal_error(head).status == 500 && options.body_too_large(head).status == 413,
        "answers outside the pipeline differ");
    for (const auto& route : options.routes) {
        if (route.path == "/api/small") {
            require(route.body_too_large && route.body_too_large(head).status == 500
                && route.body_too_large(head).body == R"({"error":"Internal server error","message":""})", "bodyLimit answer differs");
        }
    }
}

void checkActingFor() {
    using actio::platform::parseActingFor;
    require(parseActingFor(" discord:12_3-a ") == "discord:12_3-a" && parseActingFor("slack:" + std::string(64, 'a')).has_value(),
        "valid claim refused");
    for (const auto& bad : {std::string(), std::string("teams:1"), std::string("discord:"), std::string("discord:a b"),
                            std::string("discord:a\nb"), "slack:" + std::string(65, 'a'), "discord:" + std::string(9000, 'a')})
        require(!parseActingFor(bad), "malformed claim accepted");

    auto target = services(true, {});
    const auto log = std::make_shared<RecordedActivity>();
    target->activity = log;
    const auto local = client(target);
    const std::vector<std::pair<std::string, std::string>> claim{{"X-Actio-Acting-For", "discord:42"}};
    local.send({.method = "POST", .target = "/api/sample", .body = "{}", .headers = claim});
    local.send({.method = "DELETE", .target = "/api/nope", .headers = claim});
    local.send({.target = "/api/sample", .headers = claim});
    local.send({.method = "POST", .target = "/nope", .headers = claim});
    local.send({.method = "POST", .target = "/api/setup/x", .headers = claim});
    local.send({.method = "POST", .target = "/api/sample", .body = "{}", .headers = claim, .peer = "192.0.2.1"});
    local.send({.method = "POST", .target = "/api/sample", .body = "{}", .headers = {{"X-Actio-Acting-For", "discord:4 2"}}});
    require(log->lines == std::vector<std::string>{
        "actio-local|Concordia|cc:acting-for|POST /api/sample status=201 acting-for=discord:42",
        "actio-local|Concordia|cc:acting-for|DELETE /api/nope status=404 acting-for=discord:42"}, "acting-for lines differ");
}

// The predicates Augur will wrap around the functions hold here, and refuse a wrong result.
void checkContracts() {
    namespace platform = actio::platform;
    const auto failure = std::make_exception_ptr(std::runtime_error("broken part"));
    const auto& failed = actio::contracts::failure_reply_contract.post;
    require(failed(platform::failureReply(failure, true), failure, true)
        && failed(platform::failureReply(failure, false), failure, false)
        && !failed(platform::failureReply(failure, false), failure, true), "C-120 differs");
    platform::EnvelopePolicy policy;
    policy.origin = origin;
    portus::Headers request;
    request.add("Origin", origin);
    const auto& preflight = actio::contracts::preflight_reply_contract.post;
    require(preflight(platform::preflightReply(policy, request), policy, request)
        && !preflight(platform::preflightReply(policy, request), policy, portus::Headers()), "C-121 differs");
    const auto& claim = actio::contracts::parse_acting_for_contract.post;
    require(claim(platform::parseActingFor("slack:a"), "") && claim(std::nullopt, "") && !claim("slack:a b", "")
        && !claim("teams:a", ""), "C-122 differs");
}

void checkAccessLine() {
    using actio::platform::accessLine;
    require(accessLine("t", "GET", "/a\n", 200, 3, "u")
        == R"([http] {"ts":"t","method":"GET","path":"/a\n","status":200,"durationMs":3,"userId":"u"})"
        && accessLine("t", "GET", "/", 404, 0, "").starts_with("[http-warn] ")
        && accessLine("t", "GET", "/", 500, 0, "").starts_with("[http-error] "), "access line differs");
}
}

int main() try {
    checkHeaders();
    checkFailures();
    checkUnknownAddresses();
    checkActingFor();
    checkAccessLine();
    checkContracts();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
