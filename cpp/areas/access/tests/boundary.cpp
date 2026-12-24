// Domain: identity-access
// Node's localModeBoundary around the whole table, and the migrated routes for the owner behind Cloudflare Access.
#include <cstdio>
#include <functional>
#include "access_team.hpp"
#include "actio/local_access.hpp"
#include "vectors.hpp"

namespace {
using portus::Json;

struct EmptyPool final : portus::DbPool {
    struct Connection final : portus::DbConnection {
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}
        void execute(const portus::DbQuery&, portus::DbDeadline, portus::DbResult&) override {}
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(); }
};

// The answer of one row with the middlewares around it, as the server runs them.
portus::Reply walk(const AppFixture& fixture, const portus::RouteDef& route, const portus::HeaderList& headers,
                   const char* host = publicHost) {
    auto path = route.path;
    for (auto start = path.find('{'); start != std::string::npos; start = path.find('{'))
        path.replace(start, path.find('}', start) - start + 1, "x");
    const auto match = portus::Router({route}).match(route.method, path);
    require(match.has_value(), "route does not match its own path");
    auto request = makeRequest(route.method.c_str(), path, "127.0.0.1", host, headers, "{}");
    request.params = match->params;
    const auto& around = fixture.app.options.middlewares;
    const std::function<portus::Reply(std::size_t)> run = [&](std::size_t index) {
        return index == around.size() ? route.handler(request) : around[index](request, [&] { return run(index + 1); });
    };
    return run(0);
}

const portus::RouteDef& row(const AppFixture& fixture, std::string_view method, std::string_view path) {
    for (const auto& route : fixture.app.options.routes)
        if (route.method == method && route.path == path) return route;
    throw std::runtime_error("route missing");
}

bool refused(const portus::Reply& reply) {
    // A screen may answer 403 with a page of its own.
    return reply.status == 403 && reply.body == Json::object({{"error", "local_access_required"}}).dump();
}

portus::HeaderList visitor(std::string assertion) {
    return {{"CF-Ray", "1"}, {"Cf-Access-Jwt-Assertion", std::move(assertion)}};
}

void checkEveryRoute() {
    const Team team;
    AppFixture fixture;
    fixture.settings = tunnel;
    fixture.respond = [&](const std::string& url) { return team.answer(url); };
    fixture.start(true);
    const auto owner = visitor(team.assertion());
    const auto forged = visitor(team.assertion("https://other.cloudflareaccess.com"));
    for (const auto& route : fixture.app.options.routes) {
        const auto name = route.method + ' ' + route.path;
        if (refused(walk(fixture, route, owner))) throw std::runtime_error("the owner behind Access is refused: " + name);
        const bool open = (route.path == "/api/public/issues" || route.path == "/public/issues") && (route.method == "GET" || route.method == "HEAD");
        if (refused(walk(fixture, route, forged)) == open) throw std::runtime_error("the boundary differs: " + name);
    }
}

void checkOwner() {
    const Team team;
    AppFixture fixture;
    fixture.settings = tunnel;
    fixture.respond = [&](const std::string& url) { return team.answer(url); };
    fixture.start(true, std::make_shared<EmptyPool>());
    const auto& me = row(fixture, "GET", "/api/auth/me");
    // Twice: the first call stores the owner's row, later ones answer without the database.
    for (int i = 0; i < 2; ++i) {
        require(Json::parse(walk(fixture, me, visitor(team.assertion())).body).at("access") == "cf-access"
            && Json::parse(walk(fixture, me, {}, "127.0.0.1:17880").body).at("access") == "loopback", "way in differs");
    }
}

// With ACTIO_TUNNEL_AUTH=cernere nobody behind the tunnel is the owner. A login passes the boundary as itself.
void checkLogin() {
    const Team team;
    AppFixture fixture;
    fixture.settings = tunnel;
    fixture.settings["ACTIO_TUNNEL_AUTH"] = "cernere";
    fixture.settings["CERNERE_URL"] = "http://cernere.test";
    fixture.settings["JWT_SECRET"] = vectors::hmacKey();
    fixture.respond = [&](const std::string& url) { return team.answer(url); };
    fixture.start(true, std::make_shared<EmptyPool>());
    const auto anonymous = visitor(team.assertion());
    auto login = anonymous;
    login.emplace_back("Authorization", "Bearer " + actio::access::signServiceToken(Json::object({{"sub", "user"}}), vectors::hmacKey()));
    for (const char* path : {"/api/auth/me", "/api/tasks", "/api/teams"}) {
        const auto& route = row(fixture, "GET", path);
        require(walk(fixture, route, anonymous).status == 401, "a visitor without a login became the owner");
        const auto reply = walk(fixture, route, login);
        require(!refused(reply) && !Json::parse(reply.body).find("localMode"), "a login is refused or became the owner");
    }
    require(refused(walk(fixture, row(fixture, "GET", "/api/tasks"), login, "elsewhere.example.test")), "a login passed outside the tunnel");
}
}

int main() try {
    checkEveryRoute();
    checkOwner();
    checkLogin();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
