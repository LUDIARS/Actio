// One lock behind REST, WebSocket and the periodic job, and the hand-over to Node.
#include <future>
#include <thread>
#include "actio/app.hpp"
#include "operations.hpp"
#include "support.hpp"
#include "write_input.hpp"

namespace {
using portus::Json;

// Two projects: p is the caller's, q belongs to someone else.
struct FixturePool final : portus::DbPool {
    std::mutex mutex;
    std::vector<std::string> deletes;
    std::vector<std::string> owners;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}

    private:
        FixturePool& pool_;
        bool projects_ = false;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            const auto row = [&](std::string_view id) {
                result.append({id, "計画", "github", R"({"owner":"o","repo":"r","token":"plain-fixture"})", "15", std::nullopt, std::nullopt,
                               R"({"dailyCheckTime":"23:59"})", id == "q" ? "other" : "actio-local"});
            };
            if (query.sql.starts_with("DECLARE")) projects_ = query.sql.contains("FROM pm_projects");
            else if (query.sql.starts_with("FETCH")) { if (projects_) row("p"); }
            else if (query.sql.starts_with("DELETE FROM pm_projects")) {
                const std::lock_guard lock(pool_.mutex);
                pool_.deletes.emplace_back(*query.params.at(0));
            } else if (query.sql.contains("INSERT INTO pm_projects")) {
                pool_.owners.emplace_back(*query.params.at(5));
            } else if (query.sql.contains("'hasToken'")) {
                result.append({R"({"id":"new","name":"計画","source":"github","sourceConfig":{"hasToken":true}})"});
            } else if (query.sql.contains("FROM pm_projects")) {
                const auto id = query.params.at(0).value();
                const std::lock_guard lock(pool_.mutex);
                if (id != "missing" && std::ranges::find(pool_.deletes, id) == pool_.deletes.end()) row(id);
            }
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(*this); }
};

struct SilentLog final : actio::ActivityLog {
    std::mutex mutex;
    std::vector<std::string> lines;
    void write(std::string_view, std::string_view, std::string_view action, std::string_view detail) override {
        const std::lock_guard lock(mutex);
        lines.push_back(std::string(action) + ' ' + std::string(detail));
    }
    Json recent(std::size_t) override { return {}; }
};

struct Fixture {
    std::shared_ptr<FixturePool> pool = std::make_shared<FixturePool>();
    std::shared_ptr<SilentLog> log = std::make_shared<SilentLog>();
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    std::string nodePort;
    actio::PmFetch node;
    std::optional<actio::App> app;
    std::optional<portus::Router> router;

    void start() {
        services->activity = log;
        services->setting = [this](const std::string& key) { 
            return key == "ACTIO_PM_NODE_PORT" ? nodePort
                : key == "ACTIO_CONFIG_KEY" ? "fixture-key-of-32-characters-long" : std::string();
        };
        app = actio::assembleApp("test", services, node);
        router.emplace(app->options.routes);
    }
    portus::Reply send(const char* method, const std::string& path, const char* peer = "127.0.0.1", std::string body = {}) {
        const auto match = router->match(method, path);
        require(match.has_value(), "route missing");
        portus::RequestContext request;
        request.method = method;
        request.path = path;
        request.params = match->params;
        request.body = std::move(body);
        request.remote_addr = peer;
        request.headers.add("Host", "127.0.0.1");
        return match->def->handler(request);
    }
    Json command(const char* action, const Json& payload) {
        for (const auto& command : app->commands)
            if (command.module == "pm" && command.action == action) {
                actio::Call call(*services, {"actio-local", "", "", "general", actio::Access::Loopback},
                                 std::chrono::steady_clock::now() + command.timeout);
                return command.run(call, payload);
            }
        throw std::runtime_error("command missing");
    }
    void tick() {
        for (const auto& job : app->jobs)
            if (job.name == "pm") {
                actio::Call call(*services, {}, std::chrono::steady_clock::now() + job.timeout);
                return job.run(call);
            }
        throw std::runtime_error("job missing");
    }
};

const std::string project = "/api/pm/projects/p";
const auto target = Json::object({{"id", "p"}});

void checkOneSync() {
    Fixture f;
    std::promise<void> entered, release;
    auto gate = release.get_future().share();
    std::atomic<int> requests = 0;
    f.services->fetch = [&](const std::string&, const portus::FetchRequest&) {
        if (++requests == 1) {
            entered.set_value();
            gate.wait();
        }
        return portus::FetchResponse{200, {}, "[]"};
    };
    f.start();
    auto running = std::async(std::launch::async, [&] { return f.send("POST", project + "/sync"); });
    entered.get_future().wait();
    // Released even when a check fails, so the test cannot hang.
    struct Open { std::promise<void>& gate; bool open = false; void now() { if (!std::exchange(open, true)) gate.set_value(); } ~Open() { now(); } } open{release};

    const auto busy = f.send("POST", project + "/sync");
    require(busy.status == 409 && Json::parse(busy.body).at("error") == Json("プロジェクト p は同期中です"), "second sync over REST admitted");
    require(failure([&] { f.command("sync", target); }) == "プロジェクト p は同期中です", "second sync over WebSocket admitted");
    f.tick();
    require(requests == 1, "the periodic job synchronized a busy project");
    require(f.send("DELETE", project).status == 409 && failure([&] { f.command("delete_project", target); }) == "同期中のため削除できません"
        && f.pool->deletes.empty(), "busy project deleted");
    require(Json::parse(f.send("GET", project + "/sync/status").body).at("status") == Json("syncing"), "running sync not shown");
    require(f.send("POST", "/api/pm/projects/q/sync").status == 200, "another project was blocked");
    open.now();
    require(running.get().status == 200 && Json::parse(f.send("GET", project + "/sync/status").body).at("status") == Json("idle"), "lock not released");

    requests = 1;
    f.tick();
    require(requests == 3, "due project not synchronized by the periodic job");
    require(f.send("DELETE", project).status == 200 && f.pool->deletes == std::vector<std::string>{"p"}, "idle project kept");
    require(f.log->lines.back() == "PMプロジェクト削除 「計画」", "deletion not logged");
    for (const auto* path : {"/api/pm/projects/missing/sync", "/api/pm/projects/missing/sync/status", "/api/pm/projects/missing"})
        require(f.send(std::string_view(path).ends_with("sync") ? "POST" : std::string_view(path).ends_with("status") ? "GET" : "DELETE", path).status == 404,
            "missing project found");
    require(f.send("POST", project + "/sync", "192.0.2.1").status == 403, "remote caller admitted");
}

// The caller found the project, and a deletion finished before the caller got the lock.
void checkDeletedMeanwhile() {
    Fixture f;
    int requests = 0;
    f.services->fetch = [&](const std::string&, const portus::FetchRequest&) { ++requests; return portus::FetchResponse{200, {}, "[]"}; };
    f.start();
    actio::pm::Operations operations;
    operations.remove(*f.services, "p");
    for (int i = 0; i < 2; ++i)
        require(failure([&] { operations.synchronize(*f.services, "p"); }) == "Project not found", "deleted project synchronized or lock kept");
    require(failure([&] { operations.remove(*f.services, "p"); }) == "Project not found" && f.pool->deletes.size() == 1, "project deleted twice");
    // The periodic job still holds the row it listed before the deletion.
    f.tick();
    require(requests == 0 && !operations.running("p"), "work done for a deleted project");
    f.pool->deletes.clear();
    f.services->stop();
    f.tick();
    require(requests == 0, "a sync started while stopping");
}

void checkCreator() {
    Fixture f;
    f.start();
    const auto reply = f.send("POST", "/api/pm/projects", "127.0.0.1",
        R"({"name":"計画","source":"github","sourceConfig":{"owner":"o","repo":"r","token":"plain-fixture"}})");
    require(reply.status == 201 && f.pool->owners == std::vector<std::string>{"actio-local"}
        && f.log->lines == std::vector<std::string>{"PMプロジェクト作成 「計画」(github)"}, "creation not stored or logged once");
    require(f.send("POST", "/api/pm/projects", "192.0.2.1", "{}").status == 403, "remote creation admitted");
    require(f.send("POST", "/api/pm/projects", "127.0.0.1", "{}").status == 400 && f.log->lines.size() == 1, "invalid creation logged");
}

void checkFailureReleases() {
    Fixture f;
    f.services->fetch = [](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse { throw portus::FetchError("connection reset"); };
    f.start();
    for (int i = 0; i < 2; ++i) {
        const auto reply = f.send("POST", project + "/sync");
        require(reply.status == 200 && Json::parse(reply.body).at("result").at("errors") == Json::array({"fetch failed"})
            && !reply.body.contains("plain-fixture"), "failed sync kept the lock or showed the token");
    }
}

void checkNodeOwnsTheSync() {
    Fixture f;
    f.nodePort = "17999";
    std::vector<std::string> relayed;
    f.node = [&](const std::string& path, const portus::FetchRequest& request) {
        relayed.push_back(request.method + ' ' + path);
        return portus::FetchResponse{409, {}, R"({"error":"busy"})"};
    };
    f.services->fetch = [&](const std::string& url, const portus::FetchRequest& request) {
        relayed.push_back(request.method + ' ' + url);
        return url.ends_with("/sync")
            ? portus::FetchResponse{200, {}, R"({"result":{"created":1,"updated":2,"conflicts":0,"errors":[]},"lastSyncedAt":"t"})"}
            : portus::FetchResponse{409, {}, R"({"error":"同期中のため削除できません"})"};
    };
    std::vector<std::string> pushed;
    f.services->push->connect([&](std::vector<std::string> users, Json message) { pushed.push_back(users.front() + ' ' + message.dump()); });
    f.start();
    require(f.send("POST", project + "/sync").status == 409 && f.send("DELETE", project).status == 409, "REST did not reach Node");
    require(f.command("sync", Json::object({{"id", "q"}})).at("lastSyncedAt") == Json("t"), "WebSocket sync did not reach Node");
    require(failure([&] { f.command("delete_project", target); }) == "同期中のため削除できません", "Node's refusal lost");
    f.tick();
    require(relayed == std::vector<std::string>{"POST /api/pm/projects/p/sync", "DELETE /api/pm/projects/p",
        "POST http://127.0.0.1:17999/api/pm/projects/q/sync", "DELETE http://127.0.0.1:17999/api/pm/projects/p"}
        && f.pool->deletes.empty() && f.log->lines.empty(), "work done twice while Node owns it");
    require(pushed.size() == 1 && pushed.front().starts_with("other ") && pushed.front().contains("pm.sync_completed"), "owner not told");
}
}

int main() { return runChecks(checkOneSync, checkDeletedMeanwhile, checkCreator, checkFailureReleases, checkNodeOwnsTheSync); }
