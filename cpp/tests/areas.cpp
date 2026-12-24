// Domain: service-runtime
// The seam in actio/area.hpp: discovery, route order, guards, one lease per call, and jobs staying off by default.
#include <atomic>
#include <cstdio>
#include <future>
#include <set>
#include <stdexcept>
#include <thread>
#include "actio/app.hpp"
#include "planning_scope.hpp"
#include "write_input.hpp"

namespace {
using portus::Json;
using actio::Guard;
using actio::HttpCall;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct FixturePool final : portus::DbPool {
    int leases = 0;
    std::string membership;
    std::vector<std::string> locks;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}

    private:
        FixturePool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            if (query.sql.contains("pg_advisory_xact_lock")) {
                pool_.locks.emplace_back(*query.params.at(0));
                result.append({""});
            }
            if (query.sql.starts_with("LOCK TABLE")) pool_.locks.emplace_back("tasks");
            if (query.sql.contains("FROM team_refs") && query.params.at(0) == "team") result.append({"1"});
            if (query.sql.contains("FROM team_members") && !pool_.membership.empty()) result.append({pool_.membership});
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        ++leases;
        return std::make_unique<Connection>(*this);
    }
};

struct FixedIdentity final : actio::Identity {
    actio::Principal principal;
    actio::Principal resolve(const portus::RequestContext&) override { return principal; }
};

portus::Reply send(const portus::Router& router, const char* method, const char* path, const char* body = "",
                   const char* peer = "127.0.0.1") {
    const auto match = router.match(method, path);
    require(match.has_value(), "route missing");
    portus::RequestContext request;
    request.method = method;
    request.path = path;
    request.params = match->params;
    request.body = body;
    request.remote_addr = peer;
    request.headers.add("Host", "127.0.0.1:17880");
    return match->def->handler(request);
}

portus::Reply who(HttpCall& call) {
    call.db();
    call.db();
    return actio::privateJson(Json::object({{"id", call.principal.id}, {"team", call.teamRole}}));
}

void sample(actio::Area& area) {
    area.route("GET", "/api/sample/{id}", Guard::user(), [](HttpCall& call) {
        return actio::privateJson(Json::object({{"id", call.param("id")}}));
    });
    area.route("GET", "/api/sample/fixed", Guard::open(), [](HttpCall&) { return portus::text("fixed"); });
    area.route("POST", "/api/sample", Guard::user(), [](HttpCall& call) { return actio::privateJson(call.body(), 201); });
    area.route("GET", "/api/sample/admin/only", Guard::hasRole("admin"), who);
    area.route("GET", "/api/sample/teams/{teamId}", Guard::teamMember(), who);
    area.route("PUT", "/api/sample/teams/{teamId}", Guard::teamLeader(), who);
    // Registered after the migrated GET /api/tasks/{id}, yet the literal must win.
    area.route("GET", "/api/tasks/sample", Guard::open(), [](HttpCall&) { return portus::text("literal"); });
    area.command("sample", "echo", [](actio::Call&, const Json& payload) { return payload; });
    area.every("sample", std::chrono::minutes(1), [](actio::Call&) {});
}

void checkRoutes() {
    auto pool = std::make_shared<FixturePool>();
    auto services = actio::makeServices(true, pool);
    auto app = actio::assembleApp("test", services, {{"sample", sample}});
    require(app.commands.size() == 1 && app.jobs.size() == 1, "command or job lost");
    const portus::Router router(app.options.routes);
    require(send(router, "GET", "/api/sample/fixed").body == "fixed", "parameter shadowed a literal route");
    require(send(router, "GET", "/api/tasks/sample").body == "literal", "migrated parameter route shadowed an area");
    require(send(router, "GET", "/api/health/live").status == 200, "migrated route lost");
    require(send(router, "GET", "/api/sample/x", "", "192.0.2.1").status == 403, "remote caller admitted");
    require(send(router, "GET", "/api/sample/x").status == 200 && pool->leases == 0, "lease taken without a query");
    require(send(router, "POST", "/api/sample", "{").body == R"({"error":"invalid_json"})"
        && send(router, "POST", "/api/sample", "[]").status == 400
        && send(router, "POST", "/api/sample", R"({"a":1})").status == 201, "body handling differs");
    require(send(router, "GET", "/api/sample/admin/only").status == 403 && pool->leases == 0, "owner became an admin");
    const auto owner = send(router, "PUT", "/api/sample/teams/team");
    require(owner.status == 200 && Json::parse(owner.body).at("team") == "leader" && pool->leases == 1,
        "owner does not lead a synced team on one lease");
    require(send(router, "GET", "/api/sample/teams/missing").status == 403, "owner entered an unknown team");

    auto identity = std::make_shared<FixedIdentity>();
    services->identity = identity;
    require(send(router, "GET", "/api/sample/x").status == 401, "anonymous caller admitted");
    identity->principal = {"user", "User", "", "general", actio::Access::Token};
    require(send(router, "GET", "/api/sample/teams/team").status == 403, "non-member entered a team");
    pool->membership = "member";
    require(send(router, "GET", "/api/sample/teams/team").status == 200
        && send(router, "PUT", "/api/sample/teams/team").status == 403, "member guard differs");
    identity->principal.id = "ai:helper";
    pool->membership = "leader";
    require(send(router, "GET", "/api/sample/teams/team").status == 403, "AI member acted as a leader");
}

void checkServices() {
    auto pool = std::make_shared<FixturePool>();
    auto services = actio::makeServices(true, {});
    services->setting = [](const std::string& key) { return key == "DATABASE_URL" ? "url" : ""; };
    services->openPool = [&](std::string url) {
        require(url == "url", "pool opened with another address");
        return pool;
    };
    actio::assembleApp("test", services, {{"sample", sample}});
    require(services->pool == pool, "replaced setting did not open the pool");

    std::promise<bool> ran;
    require(services->defer("fails", std::chrono::seconds(1), [](actio::Call&) { throw std::runtime_error("expected in this test"); })
        && services->defer("works", std::chrono::seconds(1), [&](actio::Call& call) {
            call.db();
            call.releaseDb();
            call.db();
            ran.set_value(call.principal.anonymous());
        }), "deferred work refused");
    require(ran.get_future().get() && pool->leases == 2, "deferred work differs");

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    auto connection = pool->acquire(deadline);
    actio::lockPlanScopes(*connection, deadline, {"b", "a", "b"}, actio::TaskLock::Exclusive);
    require(pool->locks == std::vector<std::string>{"actio-planning:a", "actio-planning:b", "tasks"}, "lock order differs");

    // A flag set before the call ends it without connecting, so nothing leaves this test.
    services->stop();
    bool cancelled = false;
    try {
        services->fetch("http://127.0.0.1:9/", {});
    } catch (const portus::FetchCancelled&) {
        cancelled = true;
    }
    require(cancelled, "outbound request ignored the stop");

    // Work that runs while the process ends is waited for, not cut off.
    std::atomic<bool> done{false};
    require(services->defer("slow", std::chrono::seconds(1), [&](actio::Call&) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        done = true;
    }), "deferred work refused");
    services->finish();
    require(done && !services->defer("late", std::chrono::seconds(1), [](actio::Call&) {}), "deferred work was cut off or taken after the end");
}

// Handlers wait for services that do not answer. One past a limit is told so at once, whatever its route answers for a
// failed service, and a handler whose caller hangs up stops waiting.
void checkOutboundLimit() {
    auto services = actio::makeServices(true, {});
    std::atomic<bool> released{false};
    std::atomic<int> asked{0};
    services->fetch = [&](const std::string&, const portus::FetchRequest& request) {
        ++asked;
        while (!released) {
            if (request.cancel && *request.cancel) throw portus::FetchCancelled();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return portus::FetchResponse{200, {}, {}};
    };
    auto app = actio::assembleApp("test", services, {});
    const auto sweep = actio::limitOutbound(app, 3, 2);
    using Caller = std::shared_ptr<std::atomic<bool>>;
    const auto send = [&](const char* method, const char* url, Caller caller = std::make_shared<std::atomic<bool>>(false)) {
        portus::RequestContext request;
        request.method = method;
        request.disconnected = caller;
        portus::FetchRequest outgoing;
        outgoing.method = method;
        return app.options.middlewares.front()(request, [&]() -> portus::Reply {
            try {
                return portus::text("", services->fetch(url, outgoing).status);
            } catch (const portus::FetchCancelled&) {
                return portus::text("", 499);
            } catch (const portus::FetchError&) {
                return portus::text("", 502);
            }
        }).status;
    };
    const auto start = [&](const char* method, const char* url, Caller caller = std::make_shared<std::atomic<bool>>(false)) {
        const int before = asked;
        auto running = std::async(std::launch::async, send, method, url, caller);
        for (int i = 0; i < 5000 && asked == before; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        require(asked == before + 1, "a handler below the limit was refused");
        return running;
    };
    const auto first = std::make_shared<std::atomic<bool>>(false), second = std::make_shared<std::atomic<bool>>(false);
    auto read = start("GET", "http://slow/a", first), write = start("POST", "http://slow/b", second);
    require(send("GET", "http://slow/c") == 503 && asked == 2, "a third handler waits for the same service");
    auto other = start("GET", "http://other/");
    require(send("GET", "http://third/") == 503 && asked == 3, "a handler past the total waits as well");
    // A job is never refused.
    auto job = std::async(std::launch::async, [&] { return services->fetch("http://slow/", {}).status; });
    for (int i = 0; i < 5000 && asked < 4; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    *first = *second = true;
    sweep();
    require(read.get() == 499, "a read outlives its caller");
    auto next = start("GET", "http://slow/d");
    services->stop();
    sweep();
    require(other.get() == 499 && next.get() == 499, "a read outlives the process");
    released = true;
    require(write.get() == 200 && job.get() == 200, "a write or a job was cut off");
}

void checkCollisions() {
    const auto collide = [](actio::Area& area) {
        area.route("GET", "/api/tasks/{other}", Guard::user(), who);
    };
    bool refused = false;
    try {
        actio::assembleApp("test", actio::makeServices(true, {}), {{"collide", collide}});
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    require(refused, "two routes for one address accepted");
}

void checkDiscovery() {
    std::set<std::string> names;
    for (const auto& area : actio::areaEntries()) require(names.insert(area.name).second, "area listed twice");
    actio::assembleApp("test", actio::makeServices(true, {}));
    actio::assembleApp("test", actio::makeServices(false, {}));
}

void checkJobs() {
    const auto setting = [](std::string value) { return [value](const std::string&) { return value; }; };
    require(!actio::backgroundJobsEnabled(setting("")) && !actio::backgroundJobsEnabled(setting("0"))
        && actio::backgroundJobsEnabled(setting("1")), "background jobs setting differs");
    std::atomic<int> runs{0};
    portus::EventLoop loop;
    {
        std::vector<actio::Job> jobs;
        jobs.push_back({"fails", std::chrono::milliseconds(5), [&](actio::Call&) {
            ++runs;
            throw std::runtime_error("expected in this test");
        }, true});
        actio::JobRunner runner(loop, actio::makeServices(true, {}), std::move(jobs));
        loop.set_timer(60, [&] { loop.stop(); });
        loop.run();
    }
    require(runs > 1, "a failed job stopped its schedule");
}
}

int main() try {
    checkRoutes();
    checkServices();
    checkOutboundLimit();
    checkCollisions();
    checkDiscovery();
    checkJobs();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
