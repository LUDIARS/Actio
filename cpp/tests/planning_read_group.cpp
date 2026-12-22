#include <cstdio>
#include <stdexcept>
#include "actio/concordia_routes.hpp"

namespace {
using portus::Json;
constexpr std::string_view hashA = "4775211cde433aae0fe1ca4ef41ad0027a4e5585eec9a5fb71ea91ac45366d44";
constexpr std::string_view hashB = "5be63ed1929c63771f94ce09dfc478e08c859313339c316779a0231a5d100416";
constexpr std::string_view hashC = "972fd8c226266d7edd0c35811d9cc4c98fc5e8f7619f727b5bf727756e6c0cf8";

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// Reference hashes above come from JSON.stringify with Node's column order and row types. PostgreSQL's timestamp
// text goes into the hash as is; CTest runs this with TZ=Asia/Tokyo because the times are UTC whatever TZ is set.
std::vector<Json> backlog() {
    auto a = Json::parse(R"({
        "id":"a","title":"［内］ＤＢ 認証移行","description":"line\n\t\b\f\u007f","requirements":null,
        "status":"todo","priority":"medium","assigneeId":null,"projectId":"p","deadline":"2026-11-01 23:59:59.25",
        "estimatedMinutes":120,"sprintId":"s1","category":null,"groupId":null,"position":2,
        "executorType":"human","aiExecutor":null,"isCriticalPath":true,"slackDays":1e-6,
        "criticalPathError":null,"blockedBy":["before"],"durationDays":null,"updatedAt":"2026-11-01 00:00:00"
    })");
    auto b = a;
    b.set("id", "b");
    b.set("title", "DB 認証移行 ［外］");
    b.set("estimatedMinutes", 180);
    b.set("position", 4);
    auto c = a;
    c.set("id", "c");
    c.set("projectId", "other");
    return {a, c, b};
}

struct PlanningPool final : portus::DbPool {
    std::vector<Json> tasks = backlog();
    Json groups = Json::array();
    int acquired = 0;
    bool failPlacement = false;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(PlanningPool& pool) : pool_(pool) {}

        void begin(portus::DbDeadline) override {
            require(!transaction_, "nested planning transaction");
            transaction_ = true;
        }

        void commit(portus::DbDeadline) override {
            if (!group_.is_null()) {
                pool_.groups.push_back(group_);
                for (auto& task : pool_.tasks) {
                    for (const auto& id : grouped_.items()) {
                        if (task.at("id") == id) task.set("groupId", group_.at("id"));
                    }
                }
            }
            transaction_ = false;
        }

        void rollback(portus::DbDeadline) override {
            group_ = Json();
            grouped_ = Json();
            transaction_ = false;
        }

    private:
        PlanningPool& pool_;
        bool transaction_ = false;
        bool readOnly_ = false;
        bool planLock_ = false;
        bool tableLock_ = false;
        bool rowsLocked_ = false;
        Json group_;
        Json grouped_;

        void readTasks(const portus::DbQuery& query, portus::DbResult& result) {
            require(query.sql.contains("t.team_id = $1 AND t.lane = 'backlog'"), "unscoped backlog");
            const auto selected = readOnly_ ? Json() : Json::parse(query.params.at(1).value());
            if (readOnly_) {
                require(query.sql.contains("ORDER BY COALESCE(p.position, 0), t.created_at, t.id LIMIT $2 OFFSET $3"),
                    "wrong backlog ordering");
            } else {
                require(tableLock_ && query.sql.contains("FOR UPDATE OF t"), "snapshots read without task lock");
                rowsLocked_ = true;
            }
            for (const auto& task : pool_.tasks) {
                bool include = readOnly_;
                for (const auto& id : selected.items()) include = include || id == task.at("id");
                if (include) {
                    const auto row = task.dump();
                    result.append({row});
                }
            }
        }

        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            if (query.sql.starts_with("INSERT INTO users")) return;
            if (query.sql == "SELECT 1 FROM team_refs WHERE id = $1") {
                if (query.params.at(0) == "team") result.append({"1"});
                return;
            }
            require(transaction_, "planning query outside transaction");
            if (query.sql.starts_with("SET TRANSACTION") && query.sql.contains("REPEATABLE READ, READ ONLY")) {
                readOnly_ = true;
            } else if (query.sql.contains("FROM tasks t")) {
                readTasks(query, result);
            } else if (query.sql.contains("SELECT json_build_object") && query.sql.contains("FROM backlog_groups")) {
                require(readOnly_ && query.sql.contains("ORDER BY created_at, id"), "group read order changed");
                for (const auto& group : pool_.groups.items()) {
                    const auto row = group.dump();
                    result.append({row});
                }
            } else if (query.sql.contains("FROM sprints")) {
                require(readOnly_ && query.sql.contains("ORDER BY starts_on, id"), "sprint read order changed");
                result.append({R"({"id":"s1","teamId":"team","name":"sprint","goal":null,"startsOn":"2026-11-01",
                    "endsOn":"2026-11-02","originalEndsOn":"2026-11-02","cadenceDays":1,
                    "bufferEndsOn":"2026-11-03","status":"active","capacityMinutes":150,"revision":1})"});
            } else if (query.sql.contains("pg_advisory_xact_lock")) {
                require(query.params.at(0) == "actio-planning:team", "wrong planning lock");
                planLock_ = true;
                result.append({""});
            } else if (query.sql.starts_with("LOCK TABLE tasks")) {
                require(planLock_, "wrong lock order");
                tableLock_ = true;
            } else if (query.sql.contains("INSERT INTO backlog_groups")) {
                require(rowsLocked_ && query.params.at(1) == "team" && query.params.at(4) == "actio-local",
                    "unscoped group insert");
                group_ = Json::object({{"id", *query.params.at(0)}, {"name", *query.params.at(2)},
                    {"reason", *query.params.at(3)}});
            } else if (query.sql.contains("INSERT INTO backlog_placements")) {
                if (pool_.failPlacement) throw portus::DbDisconnected("fixture placement failure");
                require(query.params.at(1) == group_.at("id").as_string()
                    && query.sql.contains("DO UPDATE SET group_id = excluded.group_id"), "placement must preserve order");
                grouped_ = Json::parse(query.params.at(0).value());
            } else {
                throw std::logic_error("unexpected planning query");
            }
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        ++acquired;
        return std::make_unique<Connection>(*this);
    }
};

portus::Reply request(const portus::Router& router, std::string_view method, std::string_view path,
                      std::string_view body = "", bool forwarded = false) {
    const auto match = router.match(method, path);
    require(match.has_value(), "planning route missing");
    portus::RequestContext request;
    request.method = method;
    request.path = path;
    request.params = match->params;
    request.body = body;
    request.remote_addr = "127.0.0.1";
    request.headers.add("Host", "127.0.0.1:17880");
    if (forwarded) request.headers.add("X-Forwarded-For", "127.0.0.1");
    return match->def->handler(request);
}

constexpr std::string_view plan = "/api/teams/team/planning";
constexpr std::string_view groups = "/api/teams/team/planning/groups";

std::string groupInput(std::initializer_list<Json> snapshots) {
    return Json::object({{"name", "　認証  "}, {"reason", "　計画　"}, {"tasks", Json::array(snapshots)}}).dump();
}

Json snapshot(std::string_view id, std::string_view hash) {
    return Json::object({{"id", id}, {"fingerprint", hash}});
}

void checkList(const portus::Router& router) {
    const auto received = request(router, "GET", plan);
    require(received.status == 200, "cannot list planning");
    const auto list = Json::parse(received.body);
    const auto& tasks = list.at("tasks").items();
    require(tasks.size() == 3 && tasks.at(0).at("fingerprint") == Json(hashA)
        && tasks.at(1).at("fingerprint") == Json(hashC) && tasks.at(2).at("fingerprint") == Json(hashB),
        "backlog hash differs from Node");
    require(tasks.at(0).at("deadline") == Json(1793577599), "wrong epoch seconds");
    const auto& suggestions = list.at("suggestions").items();
    require(suggestions.size() == 1 && suggestions.front().at("ids") == Json::array({"a", "b"})
        && suggestions.front().at("reason") == "タイトルの共通語: db、認証、証移、移行", "wrong NFKC suggestions");
    const auto& impact = list.at("sprints").items().at(0).at("impact");
    require(impact.at("projectedEndsOn") == "2026-11-03" && impact.at("state") == "buffer"
        && impact.at("estimatedMinutes") == Json(420) && impact.at("overdueTaskIds") == Json::array({"a","c","b"}),
        "wrong sprint impact");
}

void checkGroup(const portus::Router& router, PlanningPool& pool) {
    const auto a = snapshot("a", hashA);
    const auto b = snapshot("b", hashB);
    const auto valid = groupInput({a, b});
    require(request(router, "POST", groups, groupInput({a, a})).status == 400, "duplicate tasks accepted");
    require(request(router, "POST", groups, groupInput({a, snapshot("b", "stale")})).status == 409,
        "stale fingerprint accepted");
    require(request(router, "POST", groups, groupInput({a, snapshot("missing", hashB)})).status == 409,
        "missing task accepted");
    require(request(router, "POST", groups, groupInput({a, snapshot("c", hashC)})).status == 400,
        "mixed projects accepted");
    pool.failPlacement = true;
    require(request(router, "POST", groups, valid).status == 503 && pool.groups.items().empty(),
        "failed placement left a group behind");
    pool.failPlacement = false;
    const auto created = request(router, "POST", groups, valid);
    require(created.status == 201, "valid snapshots rejected");
    const auto id = Json::parse(created.body).at("id");
    const auto planAfter = Json::parse(request(router, "GET", plan).body);
    const auto& stored = planAfter.at("groups").items().at(0);
    require(stored.at("id") == id && stored.at("name") == "認証" && stored.at("reason") == "計画",
        "group identity or trimmed labels changed");
    const auto& tasks = planAfter.at("tasks").items();
    require(tasks.at(0).at("groupId") == id && tasks.at(0).at("position") == Json(2)
        && tasks.at(2).at("groupId") == id && tasks.at(2).at("position") == Json(4)
        && tasks.at(0).at("fingerprint") != Json(hashA) && planAfter.at("suggestions").items().empty(),
        "placements or refreshed planning list changed");
    require(request(router, "POST", groups, valid).status == 409, "pre-group snapshots remained valid");
}

void checkSuggestionLimits(const portus::Router& router, PlanningPool& pool) {
    pool.tasks.clear();
    for (int i = 0; i < 7; ++i) {
        pool.tasks.push_back(Json::object({{"id", std::to_string(i)}, {"title", "ＤＢ 認証移行"},
            {"projectId", "other"}, {"status", "todo"}}));
    }
    const auto limited = Json::parse(request(router, "GET", plan).body);
    const auto& suggestions = limited.at("suggestions").items();
    require(suggestions.size() == 20 && suggestions.front().at("ids") == Json::array({"0","1"})
        && suggestions.back().at("ids") == Json::array({"4","6"}), "candidate count or pair order changed");

    pool.tasks.resize(2);
    for (auto& task : pool.tasks) task.set("title", "𠮷野家");
    const auto supplementary = request(router, "GET", plan);
    require(supplementary.status == 200
        && supplementary.body.contains(R"("reason":"タイトルの共通語: 𠮷、\udfb7野")"),
        "Node UTF-16 token slicing changed");
}
}

int main() try {
    auto pool = std::make_shared<PlanningPool>();
    portus::HttpServerOptions options;
    actio::addConcordiaReadRoutes(options, true, pool);
    const portus::Router router(std::move(options.routes));
    require(request(router, "GET", plan, "", true).status == 403 && pool->acquired == 0,
        "forwarded planning request reached the database");
    require(request(router, "GET", "/api/teams/unknown/planning").status == 403
        && request(router, "POST", "/api/teams/unknown/planning/groups", "bad json").status == 403,
        "team authorization followed input parsing");
    checkList(router);
    checkGroup(router, *pool);
    checkSuggestionLimits(router, *pool);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
