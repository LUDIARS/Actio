// Domain: sprint-human-gates
// The role assignment, its boundary, and the breaker answer, over a fake database.
#include <cstdio>
#include <stdexcept>
#include "actio/app.hpp"
#include "autonomous/breaker.hpp"
#include "contracts/breaker_status_contract.hpp"
#include "contracts/phase_write_contract.hpp"
#include "scrum_master/boundary.hpp"
#include "scrum_master/roles.hpp"

namespace {
using portus::Json;
using actio::sprint::Breaker;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct FixturePool final : portus::DbPool {
    std::string role = "leader", assignment, loop, client;
    std::vector<std::string> writes;
    int open = 0;
    bool committed = false, failAudit = false;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) { ++pool_.open; }
        ~Connection() override { --pool_.open; }
        void begin(portus::DbDeadline) override { pool_.committed = false; }
        void commit(portus::DbDeadline) override { pool_.committed = true; }
        void rollback(portus::DbDeadline) override { pool_.writes.clear(); }

    private:
        FixturePool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            const auto answer = [&](std::string_view table, const std::string& row) {
                if (query.sql.contains(table) && !row.empty()) result.append({row});
            };
            if (query.sql.contains("pg_advisory_xact_lock")) result.append({""});
            if (query.sql.contains("FROM team_refs")) result.append({"1"});
            answer("FROM team_members", pool_.role);
            if (query.sql.starts_with("SELECT row_to_json")) {
                answer("FROM autonomous_sprint_runs", pool_.loop);
                answer("FROM sprint_scrum_masters", pool_.assignment);
                answer("FROM api_clients", pool_.client);
                return;
            }
            if (!query.sql.contains("sprint_scrum_master")) return;
            if (pool_.failAudit && query.sql.contains("_events")) throw std::runtime_error("audit unavailable");
            std::string line(query.sql.substr(0, query.sql.find('(')));
            for (const auto& value : query.params) line += "|" + std::string(value.value_or("NULL"));
            pool_.writes.push_back(std::move(line));
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(*this); }
};

struct FixedIdentity final : actio::Identity {
    actio::Principal principal{"person", "", "", "general", actio::Access::Token};
    actio::Principal resolve(const portus::RequestContext&) override { return principal; }
};

struct Fixture {
    std::shared_ptr<FixturePool> pool = std::make_shared<FixturePool>();
    std::shared_ptr<FixedIdentity> identity = std::make_shared<FixedIdentity>();
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    std::optional<portus::Router> router;

    Fixture() {
        auto app = actio::assembleApp("test", services);
        services->identity = identity;
        router.emplace(std::move(app.options.routes));
    }
    portus::Reply send(const char* method, const char* body = "", const char* session = nullptr) {
        const std::string path = "/api/teams/team/planning/scrum-master";
        const auto match = router->match(method, path);
        require(match.has_value(), "route missing");
        portus::RequestContext request;
        request.method = method;
        request.path = path;
        request.params = match->params;
        request.body = body;
        if (session) request.headers.add("X-Actio-AI-Session", session);
        return match->def->handler(request);
    }
};

void checkBoundary() {
    using actio::sprint::isPhaseWrite;
    const std::string phase = "/api/teams/t/planning/sprints/s/phase/";
    require(isPhaseWrite("PUT", phase + "context") && isPhaseWrite("POST", phase + "decisions"), "phase write refused");
    for (const auto& [method, path] : std::vector<std::pair<std::string, std::string>>{
             {"POST", phase + "context"}, {"PUT", phase + "decisions"}, {"PUT", phase}, {"PUT", phase + "context/x"},
             {"POST", "/api/teams//planning/sprints/s/phase/decisions"}, {"POST", "/api/teams/t/planning/sprints//phase/decisions"},
             {"POST", "/x" + phase + "decisions"}, {"PATCH", "/api/tasks/id"}}) {
        const bool result = isPhaseWrite(method, path);
        require(!result && actio::contracts::phase_write.post(result, method, path), "other write admitted");
    }

    const auto pass = [](const char* method, const std::string& path, const char* holder) {
        portus::RequestContext request;
        request.method = method;
        request.path = path;
        if (holder) request.headers.add("X-Actio-Scrum-Master", holder);
        return actio::sprint::scrumMasterBoundary(request, [] { return portus::text("next"); }).status;
    };
    require(pass("PATCH", "/api/tasks/id", "terpsichore") == 403 && pass("PATCH", "/api/tasks/id", "") == 403
        && pass("DELETE", "/api/teams/t/planning/scrum-master", "someone") == 403, "declared write admitted");
    require(pass("PATCH", "/api/tasks/id", nullptr) == 200 && pass("GET", "/api/tasks", "terpsichore") == 200
        && pass("POST", phase + "decisions", "terpsichore") == 200, "allowed request refused");
}

void checkRoles() {
    Fixture f;
    auto reply = f.send("GET");
    require(reply.status == 200 && Json::parse(reply.body)
        == Json::parse(R"({"assignment":null,"canManage":true})"), "empty role differs");
    f.pool->assignment = R"({"holder":"terpsichore","clientId":"row","assignedBy":"person","assignedAt":"at"})";
    f.pool->role = "member";
    reply = f.send("GET");
    require(Json::parse(reply.body) == Json::parse(R"({"assignment":{"holder":"terpsichore","delegate":"api-client",
        "assignedBy":"person","assignedAt":"at"},"canManage":false})"), "assigned role differs");
    require(f.send("PUT", "{}").status == 403 && f.send("DELETE").status == 403, "member changed the role");

    f.pool->role = "leader";
    for (const auto* body : {"", "[]", R"({"clientId":""})", R"({"clientId":1})", R"({"other":1})"})
        require(f.send("PUT", body).status == 400, "invalid input accepted");
    require(f.send("PUT", "{}", "cc-1").status == 200 && f.pool->committed && f.pool->writes.size() == 2, "assignment lost");
    // Only a direct loopback caller may add an AI session to the audit.
    require(f.pool->writes[0].contains("|team|terpsichore|NULL|person|")
        && f.pool->writes[1].contains("|team|NULL|assign|person|NULL|"), "assignment rows differ");

    f.identity->principal = {"actio-local", "", "", "general", actio::Access::Loopback};
    f.pool->writes.clear();
    require(f.send("DELETE", "", "cc-1").status == 200 && f.pool->writes.size() == 2
        && f.pool->writes[1].contains("|remove|actio-local (ai-session:cc-1)|"), "audit lost the AI session");
    f.pool->assignment.clear();
    require(f.send("DELETE").status == 404, "missing role removed");

    f.pool->writes.clear();
    f.pool->loop = R"({"id":"run"})";
    require(f.send("PUT", "{}").status == 409 && f.pool->writes.empty(), "autonomous team got a scrum master");
    f.pool->loop.clear();
    f.pool->failAudit = true;
    bool failed = false;
    try { f.send("PUT", "{}"); } catch (const std::runtime_error&) { failed = true; }
    require(failed && f.pool->writes.empty() && !f.pool->committed, "assignment survived a failed audit");
}

void checkClients() {
    Fixture f;
    const auto client = [](const char* user, const char* scopes, const char* active) {
        return std::string(R"({"id":"row","userId":")") + user + R"(","isActive":)" + active + R"(,"scopes":)" + scopes + "}";
    };
    const auto put = [&](std::string row) {
        f.pool->client = std::move(row);
        f.pool->writes.clear();
        return f.send("PUT", R"({"clientId":" key "})").status;
    };
    require(put("") == 403 && put(client("person", R"(["tasks"])", "true")) == 403
        && put(client("person", R"("scrum-master")", "true")) == 403
        && put(client("person", R"(["scrum-master"])", "false")) == 403
        && put(client("other", R"(["scrum-master"])", "true")) == 403, "unusable client accepted");
    require(put(client("person", R"(["scrum-master"])", "true")) == 200
        && f.pool->writes[0].contains("|terpsichore|row|"), "row ID not stored");
    f.identity->principal.role = "admin";
    require(put(client("other", R"(["scrum-master"])", "true")) == 200, "admin could not name another client");
}

void checkSessions() {
    using actio::sprint::aiSessionActor;
    require(aiSessionActor("cc-1_A") == "ai-session:cc-1_A" && aiSessionActor(std::string(128, 'a')), "session refused");
    require(!aiSessionActor(std::nullopt) && !aiSessionActor("") && !aiSessionActor("a, b") && !aiSessionActor("a.b")
        && !aiSessionActor(std::string(129, 'a')), "malformed session accepted");
}

void checkBreaker() {
    auto pool = std::make_shared<FixturePool>();
    auto services = actio::makeServices(true, pool);
    std::string base, called;
    int status = 200;
    bool fail = false;
    services->setting = [&](const std::string& key) { return key == "CONCORDIA_URL" ? base : ""; };
    services->fetch = [&](const std::string& url, const portus::FetchRequest& request) {
        require(pool->open == 0, "lease held during outbound HTTP");
        require(request.method == "POST" && request.body == R"({"source":"actio_sprint"})" && request.timeout_ms == 5000,
            "breaker request differs");
        called = url;
        if (fail) throw portus::FetchError("timeout");
        portus::FetchResponse response;
        response.status = status;
        return response;
    };
    actio::Call call(*services, {}, std::chrono::steady_clock::now() + std::chrono::seconds(5));
    const auto check = [&](std::string url, int code) {
        base = std::move(url);
        status = code;
        called.clear();
        call.db();
        return actio::sprint::checkSprintBreaker(call);
    };
    require(check("http://127.0.0.1:1/base/", 200) == Breaker::Allowed
        && called == "http://127.0.0.1:1/v1/autonomous-loop/circuit-breaker/check", "allowed answer differs");
    require(check("http://127.0.0.1:1", 409) == Breaker::Open && check("http://127.0.0.1:1", 500) == Breaker::Unavailable
        && check("http://127.0.0.1:1", 204) == Breaker::Unavailable, "refused answer differs");
    for (const auto* url : {"", "nonsense", "ftp://127.0.0.1", "http://user:pass@127.0.0.1"})
        require(check(url, 200) == Breaker::Unavailable && called.empty(), "unusable address was called");
    fail = true;
    require(check("http://127.0.0.1:1", 200) == Breaker::Unavailable, "transport failure is not unavailable");
    for (const std::optional<int> code : {std::optional<int>(200), std::optional<int>(409), std::optional<int>(503), std::optional<int>()})
        require(actio::contracts::breaker_status.post(actio::sprint::interpretBreakerStatus(code), code), "breaker contract");
}
}

int main() try {
    checkBoundary();
    checkRoles();
    checkClients();
    checkSessions();
    checkBreaker();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
