// Domain: planning-support
// Registering a reviewed Pf spec: the order of the refusals, the locks, and fingerprints equal to Node's.
#include "praeforma/routes.hpp"
#include "fakes.hpp"

namespace {
using fakes::require;
using portus::Json;
constexpr const char* path = "/api/teams/team/planning/praeforma/projects/P/specs/s/backlog";
// sha256(JSON.stringify(...)) printed by Node for the row and the spec below.
constexpr const char* rowHash = "6a504f81c16afdc4c4d118d36e9e674e2ba4712f52836bda2ca0f051faefd530";
constexpr const char* specHash = "070b72cd31ab011034e2f9c17bb88fd6a93351bc35ea381e8a1b51711b8ab848";

Json spec(const char* status = "approved") {
    auto detail = Json::parse(R"({"spec":{"extra":1,"id":"s","projectId":"P","code":"C","title":"t","description":null,"status":"approved",
        "version":3,"priority":"must"},"targets":[{"b":1,"a":1.50}],"acceptance":[{"more":1,"text":"x","enabled":true}]})");
    auto inner = detail.at("spec");
    inner.set("status", status);
    detail.set("spec", inner);
    return detail;
}

Json input() {
    return Json::parse(R"({"assigneeId":"actio-local","deadline":"2026-12-24T10:00:00+09:00","estimatedMinutes":90,"reviewNote":" ok "})");
}

// The columns a real SELECT * would describe, with their PostgreSQL types.
void storeTask(fakes::Harness& app, const char* status = "open") {
    app.pool->rules.push_back({"SELECT * FROM tasks", [status](const fakes::Statement&) {
        return std::vector<std::vector<std::optional<std::string>>>{{"known", "K \"x\"\b\x7f", std::nullopt, "2026-12-02 03:04:05.6789", "5",
            R"({"a": {"9": 1e3, "10": null}, "z": 1.0})", "1.25", "1e-07", "f", status, std::nullopt, std::nullopt, "human", std::nullopt}};
    }, {{"id", 25}, {"title", 25}, {"assignee_id", 25}, {"deadline", 1114}, {"estimated_minutes", 23}, {"plugin_payload", 3802},
        {"slack_days", 701}, {"completion_score", 701}, {"is_critical_path", 16}, {"status", 25}, {"requirements", 25}, {"sprint_id", 25},
        {"executor_type", 25}, {"ai_executor", 25}}});
}

struct App : fakes::Harness {
    Json pf = spec();
    App() : Harness([](actio::Area& area) { actio::plansupport::registerSpecRoutes(area); }) {
        pool->rules.push_back({"FROM team_refs", [](const fakes::Statement&) { return std::vector<std::vector<std::optional<std::string>>>{{"1"}}; }, {}});
        setting = [](const std::string& key) { return key == "PRAEFORMA_URL" ? "http://pf/base/" : ""; };
        answer = [this](const std::string&, const portus::FetchRequest&) { return fakes::json(pf); };
    }
    void expect(const Json& body, int status, const char* text, const char* what) {
        const auto reply = send("POST", path, body.dump());
        require(reply.status == status && reply.body.contains(text), std::string(what) + ": " + std::to_string(reply.status) + ' ' + reply.body);
    }
};

void checkOrder() {
    App app;
    auto body = input();
    app.expect(body, 400, "expected string, received undefined", "a missing fingerprint");
    require(app.sent.empty(), "Pf was asked before the input was checked");
    body.set("fingerprint", "stale");
    body.set("assigneeId", "nobody");
    app.pf = spec("obsolete");
    app.expect(body, 409, "確認後に Pf 仕様が変更されています", "1. a changed spec");
    require(app.sent.size() == 1 && app.sent.front().first == "http://pf/base/api/projects/P/specs/s"
        && app.sent.front().second.timeout_ms > 0 && app.sent.front().second.timeout_ms <= 8000, "Pf request differs");
    app.pf = spec();
    app.pf.set("spec", [&] { auto inner = app.pf.at("spec"); inner.set("status", "obsolete"); return inner; }());
    body.set("fingerprint", [&] {
        // Only the obsolete spec itself knows its fingerprint; read it the way the screen does.
        return Json::parse(app.send("GET", "/api/teams/team/planning/praeforma/projects/P/specs/s").body).at("fingerprint");
    }());
    app.expect(body, 400, "廃止された仕様", "2. an obsolete spec");
    app.pf = spec();
    body.set("fingerprint", specHash);
    body.set("existingFingerprint", "other");
    app.expect(body, 400, "チームの担当者", "3. an assignee outside the team");
    body.set("assigneeId", "actio-local");
    storeTask(app);
    body.set("existingFingerprint", nullptr);
    app.expect(body, 200, R"({"id":"known","created":false})", "4. an existing task nobody reviewed");
    body.set("existingFingerprint", "other");
    app.expect(body, 409, "登録済みタスクが変更されています", "5. a changed task");
    require(app.pool->count("UPDATE tasks") == 0 && app.pool->count("INSERT INTO task") == 0, "a refused import wrote");
    body.set("existingFingerprint", rowHash);
    app.expect(body, 200, R"("created":false)", "an update");
    require(app.pool->count("UPDATE tasks") == 1 && app.pool->count("INSERT INTO task_spec_reviews") == 1
        && app.pool->count("INSERT INTO sprint_changes") == 0, "the update was not recorded once");

    App closed;
    storeTask(closed, "done");
    const auto detail = Json::parse(closed.send("GET", "/api/teams/team/planning/praeforma/projects/P/specs/s").body);
    require(detail.at("fingerprint") == Json(specHash), "the spec fingerprint differs from Node");
    body.set("existingFingerprint", detail.at("existingTask").at("fingerprint"));
    closed.expect(body, 409, "完了済みタスク", "6. a finished task");
}

void checkCreate() {
    App app;
    auto body = input();
    body.set("fingerprint", specHash);
    app.expect(body, 201, R"("created":true)", "a new task");
    const auto& pool = *app.pool;
    require(pool.position("pg_advisory_xact_lock") < pool.position("SELECT * FROM tasks")
        && pool.position("SELECT * FROM tasks") < pool.position("INSERT INTO tasks") && pool.count("LOCK TABLE") == 0
        && pool.log.back().sql == "COMMIT", "lock order differs");
    const auto& insert = pool.log[pool.position("INSERT INTO tasks")].params;
    require(insert.at(7) == "Pf C / version 3 / approved\n精査: ok\n- x" && insert.at(8) == "high"
        && insert.at(9) == "2026-12-24T01:00:00.000Z" && insert.at(12) == "team:P:s", "stored task differs");
    require(pool.log[pool.position("INSERT INTO task_spec_reviews")].params.at(4) == "null", "a new task has no previous row");
}

void checkUnavailable() {
    App app;
    auto body = input();
    body.set("fingerprint", specHash);
    app.answer = [](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse { throw portus::FetchError("timed out"); };
    app.expect(body, 502, "登録前の Pf 仕様再確認に失敗しました", "an unreachable Pf");
    app.answer = [](const std::string&, const portus::FetchRequest&) { return portus::FetchResponse{404, {}, "{}"}; };
    app.expect(body, 404, "Pf に見つかりません", "a specification Pf does not have");
    app.setting = [](const std::string&) { return ""; };
    app.expect(body, 502, "登録前の Pf 仕様再確認に失敗しました", "a missing address");
    require(app.pool->count("BEGIN") == 0, "a transaction started without a fresh spec");
}
}

int main() {
    return fakes::run("order", checkOrder) | fakes::run("create", checkCreate) | fakes::run("unavailable", checkUnavailable);
}
