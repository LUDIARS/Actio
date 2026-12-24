// Domain: task-modules
#include <chrono>
#include <cstdio>
#include <future>
#include <stdexcept>
#include "core_fixture.hpp"
#include "actio/public_issues.hpp"

namespace {
using portus::Json;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class Pool final : public portus::DbPool {
public:
    int leases = 0;
    bool commentStored = false;
    Json fieldValue;

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        ++leases;
        return std::make_unique<Connection>(*this);
    }

private:
    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(Pool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}

    private:
        Pool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            const auto sql = query.sql;
            if (sql.contains("INSERT INTO users")) return;
            if (sql.starts_with("SELECT owner_id, assignee_id, team_id FROM tasks")) {
                if (query.params.at(0) == "task-1") result.append({"actio-local", std::nullopt, std::nullopt});
            } else if (sql.contains("INSERT INTO comments")) {
                require(query.params.at(3) == "actio-local" && query.params.at(4) == "hello", "invalid comment insert");
                pool_.commentStored = true;
            } else if (sql.contains("INSERT INTO custom_field_values")) {
                require(sql.contains("ON CONFLICT (module_id, field_id, target_type, target_id)"), "missing upsert key");
                pool_.fieldValue = Json::parse(query.params.at(5).value());
            } else if (sql.contains("FROM custom_field_values")
                       || sql.contains("FROM comments") || sql.contains("FROM issue_links")) {
                require(query.params.at(0) == "task" && query.params.at(1) == "task-1", "unscoped extension read");
            } else if (sql.contains("SELECT source_ref, status FROM tasks")) {
                require(sql.contains("project_id = $1") && sql.contains("public_hidden = false")
                    && query.params.at(0) == "At" && query.params.at(1) == "[\"B-1\"]", "unscoped bounty status read");
                result.append({"B-1", "in_progress"});
            } else if (sql.contains("FROM tasks WHERE project_id = $1")) {
                require(sql.contains("kind = 'issue'") && sql.contains("public_hidden = false")
                    && sql.contains("IS DISTINCT FROM 'concordia.bounty.v1'") && sql.contains("LIMIT 500")
                    && !sql.contains("description"),
                    "unsafe public task projection");
                result.append({R"({"id":"task-1","title":"Public task","summary":null})"});
            } else {
                throw std::runtime_error("unexpected query");
            }
        }
    };
};

portus::Reply request(const portus::Router& router, std::string method, std::string url,
                     std::string body = {}, bool direct = false) {
    const auto match = router.match(method, url);
    if (!match) return portus::Reply(404);
    portus::RequestContext context;
    context.method = std::move(method);
    context.path = url.substr(0, url.find('?'));
    context.remote_addr = direct ? "127.0.0.1" : "192.0.2.1";
    context.headers.add("host", "127.0.0.1:3000");
    context.params = match->params;
    context.query = match->query;
    context.body = std::move(body);
    return match->def->handler(context);
}

void privateExtensions() {
    auto pool = std::make_shared<Pool>();
    auto fields = std::make_shared<actio::IssueFields>();
    auto events = std::make_shared<actio::CommentEvents>();
    portus::HttpServerOptions options;
    core_routes::add(options, true, pool, fields, events);
    const portus::Router router(std::move(options.routes));
    const auto definitions = "/api/custom-fields/definitions";
    require(request(router, "GET", definitions).status == 403, "definitions must be private");
    fields->replace("mod", Json::parse(R"({"state":{"target":"task","type":"select","label":"State",
        "required":true,"options":[{"label":"Ready","value":"ready"}]}})"));
    const auto list = request(router, "GET", definitions, "", true);
    require(Json::parse(list.body).at("fields").items().at(0).at("key") == "mod:state"
        && pool->leases == 0, "dynamic definition missing or used a DB lease");
    const auto path = "/api/custom-fields/mod/state/task/task-1";
    require(request(router, "PUT", path, R"({"value":"unknown"})", true).status == 400, "invalid select accepted");
    require(request(router, "PUT", path, R"({"value":null})", true).status == 400, "required value missing");
    require(request(router, "PUT", path, R"({"value":"ready"})", true).status == 200
        && pool->fieldValue == "ready", "valid custom field not saved");
    fields->replace("mod", Json::object());
    require(request(router, "PUT", path, R"({"value":"ready"})", true).status == 400, "removed declaration still writable");
    require(request(router, "GET", "/api/custom-fields/task/task-1", "", true).status == 200,
        "existing values must remain listable after a declaration is removed");
    require(request(router, "GET", "/api/links/task/task-1", "", true).status == 200, "links not readable");
    require(request(router, "GET", "/api/comments/task/task-1", "", true).status == 200, "comments not readable");

    auto captured = std::make_shared<std::promise<Json>>();
    auto observation = captured->get_future();
    const auto broken = events->subscribe([](auto, const auto&, auto) { throw std::runtime_error("subscriber"); });
    const auto listener = events->subscribe([captured, pool](auto topic, const auto& payload, auto source) {
        if (pool->commentStored && topic == "comments.created" && source == "comments") captured->set_value(payload);
    });
    require(request(router, "POST", "/api/comments",
        R"({"targetType":"task","targetId":"missing","body":"hello"})", true).status == 404 && !pool->commentStored,
        "rejected comment emitted an event");
    const auto comment = request(router, "POST", "/api/comments",
        R"({"targetType":"task","targetId":"task-1","body":"hello"})", true);
    require(observation.wait_for(std::chrono::seconds(2)) == std::future_status::ready, "comment dispatch timed out");
    const auto observed = observation.get();
    require(comment.status == 200 && observed.at("id") == Json::parse(comment.body).at("id")
        && observed.at("targetId") == "task-1" && observed.at("body") == "hello", "stored comment event missing");
    events->unsubscribe(listener);
    events->unsubscribe(broken);
}

void publicIssues() {
    auto pool = std::make_shared<Pool>();
    portus::HttpServerOptions options;
    auto clock = std::chrono::steady_clock::now();
    int calls = 0;
    bool reachable = true;
    bool reportsReachable = true;
    actio::addPublicIssueRoutes(options, pool, [&](std::string_view path, auto) {
        ++calls;
        if (!reachable) return Json();
        if (path == "/v1/projects/public-issues") return Json::parse(R"({"projects":[{"code":"At"},"At"]})");
        require(path == "/v1/bounty/public-reports?project=At", "Cc request for a private project");
        if (!reportsReachable) return Json();
        return Json::parse(R"({"project":"At","reports":[{"project":"At","report_id":"B-1",
            "title":"Public report","summary":"Short","reporter":"Reporter","received_at":1730000000000,
            "raw_body":"private","platform_id":"private"}, {"project":"Private","report_id":"B-2","title":"hidden"}]})");
    }, [&] { return clock; });
    const portus::Router router(std::move(options.routes));
    require(request(router, "POST", "/api/public/issues").status == 405, "write passed public route");
    require(request(router, "GET", "/api//public/issues").status == 404, "path alias passed boundary");
    require(request(router, "GET", "/api/public/issues?project=bad%2Fcode").status == 400, "bad code accepted");
    require(request(router, "GET", "/api/public/issues?project=Private").body == R"({"projects":[]})"
        && pool->leases == 0, "private project touched DB");
    const auto reply = request(router, "HEAD", "/api/public/issues?project=At");
    require(reply.status == 200 && !reply.body.contains("raw_body") && !reply.body.contains("platform_id"),
        "report exposed upstream fields");
    const auto projects = Json::parse(reply.body).at("projects").items();
    require(projects.size() == 1 && projects.at(0).at("issues").items().size() == 1, "public issues missing");
    const auto reports = projects.at(0).at("bounty").at("issues").items();
    require(reports.size() == 1 && reports.at(0).at("taskStatus") == "in_progress"
        && reports.at(0).at("receivedAt") == "2024-10-27T03:33:20.000Z", "public report projection mismatch");
    reachable = false;
    require(request(router, "GET", "/api/public/issues").status == 200 && calls == 2, "successful cache missed");
    const auto leases = pool->leases;
    clock += std::chrono::seconds(60);
    require(request(router, "GET", "/api/public/issues").body == R"({"projects":[]})"
        && pool->leases == leases, "expired allowlist exposed tasks");
    reachable = true;
    reportsReachable = false;
    const auto fallback = Json::parse(request(router, "GET", "/api/public/issues").body);
    const auto& section = fallback.at("projects").items().at(0);
    require(!section.at("bounty").at("available").as_bool(true)
        && section.at("issues").items().size() == 1, "unavailable bounty removed Actio issues");
}
}

int main() try {
    privateExtensions();
    publicIssues();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
