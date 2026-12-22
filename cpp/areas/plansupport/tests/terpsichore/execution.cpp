// One batch handed to Concordia: reserved before the send, never sent twice, and settled by the correlation alone.
#include <future>
#include <semaphore>
#include "../fakes.hpp"
#include "terpsichore/ledger_event.hpp"
#include "terpsichore/routes.hpp"

namespace {
using namespace actio::plansupport;
using fakes::require;
using portus::Json;
using Rows = std::vector<std::vector<std::optional<std::string>>>;
const std::string base = "/api/teams/team/planning/terpsichore/execution";

const char* const plan = R"({"projectId":"At","goal":{"audience":"a","outcome":"o","successSignal":"s"},"checkpoints":[],"definitions":[],"deferred":[]})";

std::string task(const std::string& id, const std::string& sprint = "null") {
    return R"({"id":")" + id + R"(","title":"T )" + id + R"(","description":"目的","requirements":"要件","status":"open","priority":"medium",
        "assigneeId":"ai:x","projectId":"At","deadline":null,"estimatedMinutes":30,"sprintId":)" + sprint + R"(,"category":null,"groupId":null,
        "position":0,"executorType":"ai","aiExecutor":"x","isCriticalPath":false,"slackDays":null,"criticalPathError":null,"blockedBy":"[]",
        "durationDays":null,"updatedAt":"2026-12-01 00:00:00+00"})";
}

std::string record(const std::string& id, const std::string& state, const std::string& run) {
    return R"({"id":")" + id + R"(","teamId":"team","projectId":"At","state":")" + state + R"(","runId":)" + run
        + R"(,"createdAt":"2026-12-01T00:00:00.000Z","taskIds":"[\"a\"]"})";
}

struct Batch {
    fakes::Harness app{[](actio::Area& area) { registerExecutionRoutes(area); }};
    std::vector<std::string> tasks{task("a")};
    std::optional<std::string> loop, stored;
    bool reserved = true;
    portus::FetchResponse invoked = fakes::json(Json::parse(R"({"ok":true,"run":{"id":"r","status":"running"}})"));
    Json runs = Json::array();
    // Holds the deferred ledger event back, so that it never runs beside the request under test.
    std::shared_ptr<std::binary_semaphore> gate = std::make_shared<std::binary_semaphore>(0);

    ~Batch() { gate->release(); }
    Batch() {
        app.services->defer("gate", std::chrono::seconds(5), [gate = gate](actio::Call&) { gate->acquire(); });
        const auto one = [](std::string value) { return Rows{{std::move(value)}}; };
        app.pool->rules = {
            {"FROM team_refs", [=](const auto&) { return one("1"); }, {}},
            {"INSERT INTO terpsichore_runs", [=, this](const fakes::Statement& sql) {
                return reserved ? one(record(sql.params.at(0).value(), "submitting", "null")) : Rows{}; }, {}},
            {"UPDATE terpsichore_runs", [](const auto&) { return Rows{}; }, {}},
            {"FROM terpsichore_runs", [=, this](const auto&) { return stored ? one(*stored) : Rows{}; }, {}},
            {"FROM terpsichore_plans", [=](const auto&) {
                return one(Json::object({{"revision", 1}, {"input", plan}, {"updatedAt", "2026-12-01T00:00:00Z"}}).dump()); }, {}},
            {"FROM autonomous_sprint_runs", [=, this](const auto&) { return loop ? one(*loop) : Rows{}; }, {}},
            {"FROM tasks t LEFT JOIN", [this](const auto&) { Rows rows; for (const auto& row : tasks) rows.push_back({row}); return rows; }, {}},
            {"SELECT to_json(id) FROM tasks", [](const auto&) { return Rows{{R"("a")"}}; }, {}},
        };
        app.setting = [](const std::string& key) { return key == "CONCORDIA_URL" ? "http://cc" : ""; };
        app.answer = [this](const std::string& url, const portus::FetchRequest&) {
            if (url.ends_with("/templates")) return fakes::json(Json::parse(R"({"templates":[{"call_name":"impl","title":"T","is_active":true,
                "input_schema":[{"name":"task","type":"string","required":true}]}]})"));
            if (url.ends_with("/project-codes")) return fakes::json(Json::parse(R"({"project_codes":[{"code":"At","project":"Actio","repo_path":"/r"}]})"));
            if (url.ends_with("/invoke")) return invoked;
            if (url.contains("/runs?")) return fakes::json(Json::object({{"runs", runs}}));
            if (url.contains("/runs/"))
                for (const auto& run : runs.items()) if (url.ends_with('/' + run.at("id").as_string())) return fakes::json(Json::object({{"run", run}}));
            return fakes::json(Json::object({{"ok", true}}));
        };
    }

    portus::Reply start() {
        const auto shown = Json::parse(app.send("GET", base + "/preview?projectId=At").body);
        app.pool->log.clear();
        app.sent.clear();
        return app.send("POST", base, Json::object({{"projectId", "At"}, {"callName", "impl"}, {"planRevision", 1},
            {"sourceFingerprint", shown.at("sourceFingerprint")}}).dump());
    }
    // Ledger events, once the deferred work has run.
    std::size_t events() {
        std::promise<void> finished;
        app.services->defer("finished", std::chrono::seconds(5), [&](actio::Call&) { finished.set_value(); });
        gate->release();
        finished.get_future().wait();
        return sent("/v1/management/events");
    }
    std::size_t sent(const std::string& path) const {
        return static_cast<std::size_t>(std::ranges::count_if(app.sent, [&](const auto& call) { return call.first.ends_with(path); }));
    }
    std::vector<std::optional<std::string>> observed() const { return app.pool->log.at(app.pool->position("UPDATE terpsichore_runs")).params; }
};

void checkStart() {
    Batch batch;
    const auto reply = batch.start();
    require(reply.status == 202, "the batch was not accepted: " + reply.body);
    const auto& pool = *batch.app.pool;
    require(pool.position("pg_advisory_xact_lock") < pool.position("LOCK TABLE tasks")
        && pool.position("LOCK TABLE tasks") < pool.position("INSERT INTO terpsichore_runs"), "the reservation is not locked");
    const auto execution = Json::parse(reply.body).at("execution");
    require(execution.at("state") == Json("running") && execution.at("runId") == Json("r"), "the accepted run differs");
    require(batch.observed().at(0) == "r" && batch.observed().at(1) == "running", "the run was not stored");
    const auto invoked = std::ranges::find_if(batch.app.sent, [](const auto& call) { return call.first.ends_with("/invoke"); });
    require(Json::parse(invoked->second.body).at("triggered_by") == Json("terpsichore:" + execution.at("id").as_string()),
        "the correlation differs");
    require(batch.events() == 1, "the ledger did not hear of the batch once");
}

void checkConflict() {
    Batch batch;
    batch.reserved = false;
    require(batch.start().status == 409 && batch.sent("/invoke") == 0, "a second batch was sent");
    Batch owned;
    owned.tasks = {task("a", R"("loop")"), task("b")};
    owned.loop = "loop";
    const auto shown = Json::parse(owned.app.send("GET", base + "/preview?projectId=At").body).at("tasks").items();
    require(shown.size() == 1 && shown.front().at("id") == Json("b"), "the autonomous sprint was offered");
}

void checkLostAnswer() {
    for (const auto& lost : {fakes::json(Json::object(), 500), fakes::json(Json::parse(R"({"ok":false,"run":{"id":"r","status":"running"}})"))}) {
        Batch batch;
        batch.invoked = lost;
        const auto reply = batch.start();
        require(reply.status == 502 && Json::parse(reply.body).at("execution").at("state") == Json("unknown"), "a lost answer was settled");
        require(batch.sent("/invoke") == 1, "the batch was sent again");
        require(!batch.observed().at(0) && batch.observed().at(1) == "unknown", "the unknown outcome was not stored");
        require(batch.events() == 1 && batch.sent("/invoke") == 1, "the lost batch was not recorded once");
    }
}

void checkStatus() {
    const auto run = [](const char* id, const char* status, const char* origin) {
        return Json::object({{"id", id}, {"status", status}, {"triggered_by", origin}});
    };
    const auto status = [&](Json runs) {
        Batch batch;
        batch.stored = record("e", "unknown", "null");
        batch.runs = std::move(runs);
        const auto shown = Json::parse(batch.app.send("GET", base + "?projectId=At").body);
        require(batch.sent("/invoke") == 0, "a status read sent the batch");
        return shown.at("execution").at("state").as_string() + '/' + shown.at("execution").at("runId").as_string();
    };
    const auto root = run("root", "completed", "terpsichore:e");
    require(status(Json::array()) == "unknown/", "a run was invented");
    require(status(Json::array({root})) == "completed/root", "the run was not recovered");
    require(status(Json::array({root, run("twin", "running", "terpsichore:e")})) == "unknown/", "an ambiguous correlation was settled");
}

void checkEvent() {
    const auto batch = [](const char* project) { return Json::object({{"id", "e"}, {"projectId", project}}); };
    auto tasks = Json::array();
    for (int n = 0; n < 6; ++n) tasks.push_back(Json::object({{"title", "T" + std::to_string(n)}}));
    const auto event = sprintDecisionEvent(batch("At"), "impl", tasks, false, std::nullopt);
    require(event.at("event_key") == Json("terpsichore:sprint-decision:e") && event.at("summary").as_string().contains("ほか 1 件")
        && event.at("summary").as_string().contains("未確定"), "the ledger event differs");
    require(sprintDecisionEvent(batch("外"), "impl", tasks, true, "r").is_null(), "an event names no project code");
}
}

int main() {
    return fakes::run("start", checkStart) | fakes::run("conflict", checkConflict) | fakes::run("lost answer", checkLostAnswer)
        | fakes::run("status", checkStatus) | fakes::run("event", checkEvent);
}
