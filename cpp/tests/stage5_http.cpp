#include <cstdio>
#include <stdexcept>
#include "actio/concordia_routes.hpp"
#include "actio/timetable.hpp"
#include "pm_reminders.hpp"
#include "pm_source_config.hpp"
#include "pm_task_validation_write.hpp"
#include "pm_tracked_task.hpp"

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct FixturePool final : portus::DbPool {
    int acquired = 0;
    int commits = 0;
    int rollbacks = 0;
    int deletes = 0;
    int refreshes = 0;
    int graphReads = 0;
    int graphWrites = 0;
    int pmProjectUpdates = 0;
    std::string pmProjectName = "PM";

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override {
            require(!transaction_, "nested transaction");
            transaction_ = true;
        }
        void commit(portus::DbDeadline) override {
            require(transaction_, "commit without a transaction");
            transaction_ = false;
            ++pool_.commits;
        }
        void rollback(portus::DbDeadline) override {
            require(transaction_, "rollback without a transaction");
            transaction_ = false;
            ++pool_.rollbacks;
        }

    private:
        FixturePool& pool_;
        bool transaction_ = false;
        bool teamLocked_ = false;
        // The PM lists read through a cursor. Its rows are produced by the first FETCH.
        std::string cursor_;
        std::string cursorParam_;

        void lockedTask(const portus::DbQuery& query, portus::DbResult& result) const {
            require(transaction_ && query.sql.contains("FOR UPDATE"), "task must be locked");
            const auto id = query.params.at(0);
            if (id == "owned") result.append({"actio-local", std::nullopt, "team-1"});
            if (id == "sprint") result.append({"actio-local", "sprint-1", "team-1"});
            if (id == "other") result.append({"user-2", std::nullopt, "team-1"});
        }

        bool handleTaskQuery(const portus::DbQuery& query, portus::DbResult& result) {
            if (query.sql.starts_with("LOCK TABLE tasks")) {
                require(transaction_, "write lock outside a transaction");
            } else if (query.sql.contains("SELECT owner_id, sprint_id, team_id")) {
                lockedTask(query, result);
            } else if (query.sql.starts_with("DELETE FROM tasks")) {
                require(transaction_ && query.params.at(0) == "owned", "unexpected deleted task");
                ++pool_.deletes;
            } else if (query.sql.contains("pg_advisory_xact_lock")) {
                require(transaction_ && pool_.commits == 1 && query.params.at(0) == "actio-critical-path:team-1",
                    "team refresh must follow the delete commit");
                ++pool_.refreshes;
            } else if (query.sql.starts_with("SELECT count(*) FROM (SELECT t.id FROM tasks AS t")) {
                // Finished tasks accumulate, so the refresh locks the team's rows without returning them.
                require(transaction_ && query.max_rows == 1 && query.params.at(0) == "team-1"
                    && query.sql.contains("FOR UPDATE OF t") && !query.sql.contains("t.lane"),
                    "team rows must be locked without being returned");
                teamLocked_ = true;
            } else if (query.sql.starts_with("SELECT t.id, t.blocked_by")) {
                require(transaction_ && teamLocked_ && query.max_rows == portus::db_max_rows
                    && query.sql.contains("t.lane = 'backlog'") && !query.sql.contains("FOR UPDATE"),
                    "the refresh must read only the open backlog of the locked team");
                ++pool_.graphReads;
            } else if (query.sql.contains("WITH computed AS")) {
                require(transaction_ && teamLocked_ && query.params.at(1) == "team-1",
                    "team refresh outside its transaction");
                teamLocked_ = false;
                ++pool_.graphWrites;
            } else {
                return false;
            }
            return true;
        }

        void execute(const portus::DbQuery& query, portus::DbDeadline deadline, portus::DbResult& result) override {
            require(deadline > std::chrono::steady_clock::now(), "missing query deadline");
            if (query.sql.starts_with("DECLARE pm_rows")) {
                require(transaction_, "cursor outside a transaction");
                cursor_ = query.sql.substr(query.sql.find("FOR ") + 4);
                cursorParam_ = query.params.at(0).value();
                return;
            }
            if (query.sql.starts_with("FETCH FORWARD")) {
                require(transaction_ && !cursor_.empty(), "fetch without a cursor");
                return execute({cursor_, {cursorParam_}, query.max_rows}, deadline, result);
            }
            if (query.sql.starts_with("INSERT INTO users") || handleTaskQuery(query, result)) return;
            if (query.sql.contains("SELECT source, CASE")) {
                require(transaction_ && query.sql.contains("FOR UPDATE"), "project update without row lock");
                if (query.params.at(0) == "pm-1")
                    result.append({"github", query.params.at(1) == "true"
                        ? portus::DbText("enc:v1:retained") : std::nullopt});
            } else if (query.sql.contains("UPDATE pm_projects SET name")) {
                require(transaction_ && query.params.at(0) == "pm-1"
                    && query.params.at(2).value().contains("enc:v1:retained"),
                    "project update did not retain existing ciphertext");
                pool_.pmProjectName = query.params.at(1).value();
                ++pool_.pmProjectUpdates;
            } else if (query.sql.contains("FROM pm_projects")) {
                require(query.sql.contains("source_config - 'token'") && query.sql.contains("'hasToken'"),
                    "PM SQL must only project public config");
                if (query.params.empty() || query.params.at(0) == "pm-1") {
                    const auto body = portus::Json::object({
                        {"id", "pm-1"}, {"name", pool_.pmProjectName},
                        {"sourceConfig", portus::Json::object({{"owner", "org"}, {"hasToken", true}})}
                    }).dump();
                    result.append({body});
                }
            } else if (query.sql.contains("FROM pm_conflicts")) {
                require(query.sql.contains("project_id = $1 AND status = 'pending'"), "unscoped conflict list");
                if (query.params.at(0) == "pm-1")
                    result.append({R"({"id":"conflict-1","projectId":"pm-1","status":"pending"})"});
            } else if (query.sql.contains("FROM pm_tasks") && query.sql.contains("json_build_object")) {
                require(query.sql.contains("project_id = $1") || query.sql.contains("id = $1"), "unscoped task query");
                if (query.params.at(0) == "pm-1" || query.params.at(0) == "b")
                    result.append({R"({"id":"b","projectId":"pm-1","status":"open"})"});
            } else if (query.sql.contains("FROM pm_tasks")) {
                if (query.params.at(0) == "pm-1") {
                    result.append({"a", "First", "closed", "8", "[]", "[]"});
                    result.append({"b", "Second", "open", "16", R"(["user-1"])", R"(["a"])"});
                    result.append({"c", "Independent", "open", "12", "[]", R"(["outside-project"])"});
                    result.append({"cycle", "Cycle", "open", "8", "[]", R"(["cycle"])"});
                }
            } else {
                throw std::logic_error("unexpected query");
            }
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        ++acquired;
        return std::make_unique<Connection>(*this);
    }
};

portus::Reply request(const portus::Router& router, const char* method, const char* path, bool forwarded = false,
                      std::string_view body = {}) {
    const auto route = router.match(method, path);
    require(route.has_value(), "route missing");
    portus::RequestContext request;
    request.method = method;
    request.path = path;
    request.params = route->params;
    request.query = route->query;
    request.body = body;
    request.remote_addr = "127.0.0.1";
    request.headers.add("Host", "127.0.0.1:17880");
    if (forwarded) request.headers.add("X-Forwarded-For", "127.0.0.1");
    return route->def->handler(request);
}

void checkDelete(const portus::Router& router, const FixturePool& pool) {
    require(request(router, "DELETE", "/api/tasks/owned", true).status == 403 && pool.acquired == 0,
        "forwarded delete reached the DB");
    require(request(router, "DELETE", "/api/tasks/missing").status == 404, "missing task was accepted");
    require(request(router, "DELETE", "/api/tasks/other").status == 403, "another owner's task was accepted");
    require(request(router, "DELETE", "/api/tasks/sprint").status == 409, "sprint task was accepted");
    require(pool.deletes == 0 && pool.rollbacks == 3 && pool.commits == 0, "rejected delete changed the DB");
    const auto deleted = request(router, "DELETE", "/api/tasks/owned");
    require(deleted.status == 200 && portus::Json::parse(deleted.body).at("ok").as_bool()
        && pool.deletes == 1 && pool.refreshes == 1 && pool.commits == 2, "wrong delete result or side effect");
    require(pool.graphReads == 1 && pool.graphWrites == 1, "the team refresh did not finish");
}

void checkPm(const portus::Router& router, const FixturePool& pool) {
    const auto list = request(router, "GET", "/api/pm/projects");
    const auto body = portus::Json::parse(list.body);
    const auto& config = body.at("projects").items().at(0).at("sourceConfig");
    require(list.status == 200 && !config.find("token") && config.at("hasToken").as_bool(),
        "wrong public config");
    const auto detail = request(router, "GET", "/api/pm/projects/pm-1");
    require(detail.status == 200 && portus::Json::parse(detail.body).at("id") == "pm-1",
        "wrong project detail");
    require(request(router, "GET", "/api/pm/projects/missing").status == 404, "missing PM project was accepted");
    const auto updated = request(router, "PUT", "/api/pm/projects/pm-1", false,
        R"({"name":"Renamed","sourceConfig":{"owner":"org","repo":"repo"}})");
    const auto changed = portus::Json::parse(updated.body);
    require(updated.status == 200 && changed.at("name") == "Renamed" && pool.pmProjectUpdates == 1
        && !changed.at("sourceConfig").find("token"), "project update response exposed a token or omitted the update");
    const auto critical = request(router, "GET", "/api/pm/projects/pm-1/analytics/critical-path");
    const auto report = portus::Json::parse(critical.body);
    const auto& path = report.at("path").items();
    require(critical.status == 200 && path.size() == 2 && path.at(0).at("taskId") == "a"
        && path.at(1).at("taskId") == "b" && path.at(1).at("assignee") == "user-1"
        && report.at("totalEstimatedDays") == portus::Json(3) && report.at("riskLevel") == "low",
        "wrong PM critical path");
    const auto empty = request(router, "GET", "/api/pm/projects/empty/analytics/critical-path");
    require(empty.status == 200 && portus::Json::parse(empty.body).at("path") == portus::Json::array(),
        "wrong empty PM critical path");
    const auto decomposition = request(router, "GET", "/api/pm/projects/pm-1/analytics/decomposition");
    const auto candidates = portus::Json::parse(decomposition.body).at("recommendations");
    require(decomposition.status == 200 && candidates.items().size() == 1
        && candidates.items().front().at("taskId") == "b", "wrong PM decomposition");
    const auto tasks = request(router, "GET", "/api/pm/projects/pm-1/tasks");
    require(tasks.status == 200 && portus::Json::parse(tasks.body).at("tasks").items().at(0).at("id") == "b",
        "wrong PM task list");
    const auto conflicts = request(router, "GET", "/api/pm/projects/pm-1/conflicts");
    require(conflicts.status == 200 && portus::Json::parse(conflicts.body).at("conflicts").items().at(0).at("status")
        == "pending", "wrong PM conflict list");
    require(request(router, "GET", "/api/pm/tasks/missing").status == 404, "missing PM task was accepted");
    require(request(router, "POST", "/api/pm/conflicts/conflict-1/resolve", true).status == 403,
        "unauthorized PM mutation reached the handler");
}

void checkPmInputs() {
    using portus::Json;
    const auto config = Json::object({{"owner", "team"}, {"repo", "work"}});
    const auto legacy = Json::object({{"token", "legacy-plaintext"}});
    constexpr std::string_view key = "test-only-key-at-least-32-bytes-long";
    const auto sealed = actio::sealPmSourceConfig("github", config, legacy, key);
    const auto& token = sealed.at("token").as_string();
    require(token.starts_with("enc:v1:") && !token.contains("legacy-plaintext"),
        "legacy PM token was not sealed");
    require(actio::sealPmSourceConfig("github", config, sealed, {}).at("token") == token,
        "omitted PM token lost the stored ciphertext");
    require(actio::sealPmSourceConfig("github", config, legacy, key).at("token") != token,
        "new PM token seal must use fresh randomness");
    const auto reminders = actio::pmReminderSettings(Json::object({{"deadlineWarningDays", 0}}));
    require(reminders.at("deadlineWarningDays") == Json(0) && reminders.at("dailyCheckTime") == "09:00",
        "partial reminder settings dropped defaults");
    require(actio::pmReminderSettings(Json::object({{"dailyCheckTime", "24:00"}})).at("dailyCheckTime") == "09:00",
        "invalid reminder settings did not return defaults");
    const auto base = actio::pmTrackedTask(Json::object({{"title", "Base title"}, {"status", "open"}}));
    auto local = base;
    local.set("title", "Local title");
    auto external = base;
    external.set("status", "closed");
    const auto merged = actio::mergePmTrackedTask(base, local, external, Json::object());
    require(merged.at("title") == "Local title" && merged.at("status") == "closed"
        && actio::pmTrackedTaskDiffers(external, merged), "wrong three-way merge");
    const auto score = actio::scorePmTask(Json::object({{"id", "b"}, {"title", "A"}}), "2026-12-03T00:00:00.000Z");
    require(score.at("score") == Json(55) && score.at("issues").items().size() == 3,
        "wrong score for a short task without description or estimate");
}

void checkTimetable(const portus::Router& router, const FixturePool& pool) {
    const auto reply = request(router, "GET", "/api/timetable");
    const auto timetable = portus::Json::parse(reply.body);
    const auto& days = timetable.at("days").items();
    const auto& periods = timetable.at("periods").items();
    require(reply.status == 200 && days.size() == 7 && days.front() == "\xe6\x9c\x88" && days.back() == "\xe6\x97\xa5"
        && periods.size() == 11 && periods.front().at("start") == "09:30" && periods.back().at("end") == "20:30"
        && pool.acquired == 0, "wrong timetable or unexpected DB access");
}
}

int main() try {
    auto pool = std::make_shared<FixturePool>();
    portus::HttpServerOptions options;
    actio::addConcordiaReadRoutes(options, true, pool);
    actio::addTimetableRoute(options);
    const portus::Router router(std::move(options.routes));
    checkTimetable(router, *pool);
    checkDelete(router, *pool);
    checkPm(router, *pool);
    checkPmInputs();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
