#include "actio/pm_operations.hpp"
#include <cstdio>
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

portus::Reply request(const portus::Router& router, const char* method, const char* path,
                      bool forwarded = false) {
    const auto match = router.match(method, path);
    require(match.has_value(), "PM operation route missing");
    portus::RequestContext input;
    input.method = method;
    input.path = path;
    input.params = match->params;
    input.remote_addr = "127.0.0.1";
    input.headers.add("Host", "127.0.0.1");
    input.headers.add("Authorization", "Bearer incoming-only");
    input.headers.add("Cookie", "test=incoming-only");
    if (forwarded) input.headers.add("X-Forwarded-For", "127.0.0.1");
    return match->def->handler(input);
}

portus::Router routes(bool localMode, actio::PmFetch fetch = {}) {
    portus::HttpServerOptions options;
    actio::addPmOperationRoutes(options, localMode, std::move(fetch));
    return portus::Router(std::move(options.routes));
}

void checkRelay() {
    static constexpr auto prefix = "/api/pm/projects/";
    constexpr auto sync = "/api/pm/projects/pm%2F1/sync";
    constexpr auto status = "/api/pm/projects/pm%2F1/sync/status";
    constexpr auto remove = "/api/pm/projects/pm%2F1";
    int calls = 0;
    bool running = false;
    bool deleted = false;
    const auto router = routes(true, [&](const std::string& path, const portus::FetchRequest& upstream) {
        ++calls;
        require(upstream.headers == portus::HeaderList{{"Accept", "application/json"}}
            && upstream.body.empty() && !upstream.return_redirects,
            "unexpected data crossed the Node boundary");
        require(path.starts_with(prefix) && path.contains("pm%2F1"), "project ID escaped its path segment");
        if (deleted) return portus::FetchResponse{404, {}, R"({"error":"Project not found"})"};
        if (upstream.method == "GET") {
            require(path == status, "bad status path");
            return portus::FetchResponse{200, {}, running
                ? R"({"projectId":"pm/1","lastSyncedAt":null,"status":"syncing","lastResult":null})"
                : R"({"projectId":"pm/1","lastSyncedAt":null,"status":"idle","lastResult":null})"};
        }
        if (upstream.method == "DELETE") {
            require(path == remove, "bad delete path");
            if (running) return portus::FetchResponse{409, {}, R"({"error":"busy"})"};
            deleted = true;
            return portus::FetchResponse{200, {}, R"({"deleted":"pm/1"})"};
        }
        require(upstream.method == "POST" && path == sync, "bad sync request");
        if (running) return portus::FetchResponse{409, {}, R"({"error":"busy"})"};
        return portus::FetchResponse{200, {},
            R"({"result":{"created":1,"updated":0,"closed":0,"unchanged":0,"conflicts":0,"errors":[],"attemptedAt":"2026-12-01T00:00:00Z","finishedAt":"2026-12-01T00:00:01Z"},"lastSyncedAt":"2026-12-01T00:00:01Z"})"};
    });

    require(request(router, "POST", sync, true).status == 403 && calls == 0, "forwarded request reached Node");
    require(request(router, "DELETE", "/api/pm/projects/%2e%2e").status == 404 && calls == 0, "dot segment reached Node");
    running = true;
    const auto observed = request(router, "GET", status);
    require(observed.status == 200 && portus::Json::parse(observed.body).at("status") == "syncing",
            "Node in-progress status was lost");
    require(request(router, "POST", sync).status == 409 && request(router, "DELETE", remove).status == 409,
            "Node conflict was lost");
    running = false;
    const auto synced = request(router, "POST", sync);
    require(synced.status == 200 && portus::Json::parse(synced.body).at("result").at("created").as_number() == 1,
            "wrong sync result");
    const auto removed = request(router, "DELETE", remove);
    require(removed.status == 200 && portus::Json::parse(removed.body).at("deleted") == "pm/1"
            && request(router, "GET", status).status == 404, "wrong deletion result");
    require(calls == 6, "operation was retried");
}

void checkUnavailable() {
    constexpr auto path = "/api/pm/projects/p/sync";
    const auto unexpected = [](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse {
        throw std::logic_error("unauthenticated request reached Node");
    };
    require(request(routes(false, unexpected), "POST", path).status == 401, "local mode bypassed");
    require(request(routes(true), "POST", path).status == 503, "missing Node endpoint accepted");
    int attempts = 0;
    const auto offline = routes(true, [&](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse {
        ++attempts;
        throw portus::FetchError("upstream transport error");
    });
    require(request(offline, "POST", path).status == 503 && attempts == 1, "failed mutation retried");
    const auto wrong = routes(true, [](const std::string&, const portus::FetchRequest&) {
        return portus::FetchResponse{200, {}, "<html>Not Actio</html>"};
    });
    require(request(wrong, "POST", path).status == 502, "non-JSON upstream accepted");
    require(!actio::makePmNodeTransport("", 1234), "missing port configured a transport");
    try {
        (void)actio::makePmNodeTransport("1234", 1234);
        throw std::logic_error("bridge pointed at its own listener");
    } catch (const std::invalid_argument&) {
        // Self-targeting must fail before any requests are accepted.
    }
}
}

int main() try {
    checkRelay();
    checkUnavailable();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
