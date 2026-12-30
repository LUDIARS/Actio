// Domain: planning-support
// One batch handed to Concordia: reserved before the send, never sent twice, and settled by the correlation alone.
#include <array>
#include <future>
#include <semaphore>
#include "../fake_delegations.hpp"
#include "delegation/follower.hpp"
#include "terpsichore/ledger_event.hpp"
#include "terpsichore/routes.hpp"
#include "terpsichore/testing/fake_concordia.hpp"

namespace {
using namespace actio::plansupport;
using fakes::require;
using terpsichore::testing::FakeConcordia;
using portus::Json;
using Rows = std::vector<std::vector<std::optional<std::string>>>;
const std::string base = "/api/teams/team/planning/terpsichore/execution";
const std::string ledger = "/v1/management/events";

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
    fakes::Harness app{[](actio::Area& area) { registerExecutionRoutes(area, std::make_shared<DelegationFollower>()); }};
    std::vector<std::string> tasks{task("a")};
    std::optional<std::string> loop, stored;
    bool reserved = true;
    FakeConcordia concordia{"At", "impl"};
    // Holds the deferred ledger event back, so that it never runs beside the request under test.
    std::shared_ptr<std::binary_semaphore> gate = std::make_shared<std::binary_semaphore>(0);

    // Deferred fetch callbacks borrow this fixture, including on refusals and failed assertions.
    // Drain the single worker before destroying its targets, and release the gate only once.
    void drain() {
        if (!gate) return;
        auto finished = std::make_shared<std::promise<void>>();
        auto done = finished->get_future();
        if (!app.services->defer("finished", std::chrono::seconds(5), [finished](actio::Call&) { finished->set_value(); }))
            std::terminate();
        gate->release();
        gate.reset();
        if (done.wait_for(std::chrono::seconds(10)) != std::future_status::ready) std::terminate();
    }
    ~Batch() { drain(); }
    Batch() {
        app.services->defer("gate", std::chrono::seconds(5), [gate = gate](actio::Call&) { gate->acquire(); });
        const auto one = [](std::string value) { return Rows{{std::move(value)}}; };
        app.pool->rules = {
            {"FROM team_refs", [=](const auto&) { return one("1"); }, {}},
            {"INSERT INTO terpsichore_runs", [=, this](const fakes::Statement& sql) {
                return reserved ? one(record(sql.params.at(0).value(), "submitting", sql.params.at(7) ? Json(*sql.params.at(7)).dump() : "null")) : Rows{}; }, {}},
            {"UPDATE terpsichore_runs", [](const auto&) { return Rows{}; }, {}},
            {"FROM terpsichore_runs", [=, this](const auto&) { return stored ? one(*stored) : Rows{}; }, {}},
            {"FROM terpsichore_plans", [=](const auto&) {
                return one(Json::object({{"revision", 1}, {"input", plan}, {"updatedAt", "2026-12-01T00:00:00Z"}}).dump()); }, {}},
            {"FROM autonomous_sprint_runs", [=, this](const auto&) { return loop ? one(*loop) : Rows{}; }, {}},
            {"FROM tasks t LEFT JOIN", [this](const auto&) { Rows rows; for (const auto& row : tasks) rows.push_back({row}); return rows; }, {}},
            {"SELECT to_json(id) FROM tasks", [](const auto&) { return Rows{{R"("a")"}}; }, {}},
        };
        app.setting = [](const std::string& key) { return key == "CONCORDIA_URL" ? "http://cc" : ""; };
        app.answer = [this](const std::string& url, const portus::FetchRequest& request) {
            return url.ends_with(ledger) ? fakes::json(Json::object({{"ok", true}})) : concordia(url, request);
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
        drain();
        return static_cast<std::size_t>(std::ranges::count_if(app.sent, [](const auto& call) { return call.first.ends_with(ledger); }));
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
    require(batch.concordia.sends() == 1 && batch.concordia.correlation() == "terpsichore:" + execution.at("id").as_string(),
        "the correlation differs");
    require(batch.events() == 1, "the ledger did not hear of the batch once");
}

void checkConflict() {
    Batch batch;
    batch.reserved = false;
    require(batch.start().status == 409 && batch.concordia.sends() == 0, "a second batch was sent");
    Batch owned;
    owned.tasks = {task("a", R"("loop")"), task("b")};
    owned.loop = "loop";
    const auto shown = Json::parse(owned.app.send("GET", base + "/preview?projectId=At").body).at("tasks").items();
    require(shown.size() == 1 && shown.front().at("id") == Json("b"), "the autonomous sprint was offered");
}

void checkLostAnswer() {
    for (const auto lost : {FakeConcordia::Outcome::Failed, FakeConcordia::Outcome::Unconfirmed}) {
        Batch batch;
        batch.concordia.outcome = lost;
        const auto reply = batch.start();
        require(reply.status == 502 && Json::parse(reply.body).at("execution").at("state") == Json("unknown"), "a lost answer was settled");
        require(batch.concordia.sends() == 1, "the batch was sent again");
        require(!batch.observed().at(0) && batch.observed().at(1) == "unknown", "the unknown outcome was not stored");
        require(batch.events() == 1 && batch.concordia.sends() == 1, "the lost batch was not recorded once");
    }
}

void checkStatus() {
    using Runs = std::vector<std::array<const char*, 3>>;
    const auto status = [](const Runs& runs) {
        Batch batch;
        batch.stored = record("e", "unknown", "null");
        for (const auto& [id, state, correlation] : runs) batch.concordia.addRun(id, state, correlation);
        const auto shown = Json::parse(batch.app.send("GET", base + "?projectId=At").body);
        require(batch.concordia.sends() == 0, "a status read sent the batch");
        return shown.at("execution").at("state").as_string() + '/' + shown.at("execution").at("runId").as_string();
    };
    require(status({}) == "unknown/", "a run was invented");
    require(status({{"root", "completed", "terpsichore:e"}}) == "completed/root", "the run was not recovered");
    require(status({{"root", "completed", "terpsichore:e"}, {"twin", "running", "terpsichore:e"}}) == "unknown/",
        "an uncertain run was settled");
}

// Over the service link: no HTTP request to Concordia besides the ledger, and a status that only the database answers.
void checkDelegated() {
    const auto linked = [](Batch& batch) {
        const auto desk = std::make_shared<fakes::Delegations>();
        batch.app.services->delegations = desk;
        desk->pool = batch.app.pool;
        return desk;
    };
    {
        Batch batch;
        const auto desk = linked(batch);
        const auto workers = Json::parse(batch.app.send("GET", base + "/templates").body);
        require(workers.at("templates").items().empty() && workers.at("chosenOnApproval") == Json(true), "a worker can be picked");
        const auto reply = batch.start();
        const auto execution = Json::parse(reply.body).at("execution");
        require(reply.status == 202 && execution.at("runId") == Json("d1") && execution.at("state") == Json("running"), "the batch was not accepted: " + reply.body);
        require(batch.observed().at(0) == "delegation:d1" && desk->asked.contains("terpsichore:" + execution.at("id").as_string()), "the delegation was not stored");
        require(batch.events() == 1 && batch.concordia.sends() == 0, "the batch went over HTTP too");
    }
    for (const auto& [kind, status] : {std::pair{fakes::Delegations::Kind::Refused, 409}, std::pair{fakes::Delegations::Kind::Unsettled, 502}}) {
        Batch batch;
        linked(batch)->fails = kind;
        const auto reply = batch.start();
        require(reply.status == status && reply.body.contains("断りの理由") && batch.concordia.sends() == 0, "an error was answered differently: " + reply.body);
    }
    Batch batch;
    const auto desk = linked(batch);
    batch.stored = record("e", "running", R"("delegation:d1")");
    const auto shown = Json::parse(batch.app.send("GET", base + "?projectId=At").body);
    require(shown.at("execution").at("runId") == Json("d1") && shown.at("remoteStatus").is_null() && batch.app.sent.empty() && desk->reads == 0,
        "the status waited for Concordia");
    batch.stored = record("e", "submitting", R"("delegation:")");
    require(Json::parse(batch.app.send("GET", base + "?projectId=At").body).at("execution").at("runId").is_null(), "the mark is shown");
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
        | fakes::run("status", checkStatus) | fakes::run("delegated", checkDelegated) | fakes::run("event", checkEvent);
}
