// Domain: team-management
// AI members: registration against Concordia, the executor of their tasks, and notifications nobody reads.
#include "actio/team/ai_member.hpp"
#include "actio/team/notifications.hpp"
#include "contracts/ai_only_reason_contract.hpp"
#include "contracts/task_executor_contract.hpp"
#include "support.hpp"
#include "task_write_rules.hpp"
#include "write_input.hpp"

namespace {
using namespace team_test;

struct Fixture {
    std::shared_ptr<ScriptedPool> pool = std::make_shared<ScriptedPool>();
    std::shared_ptr<FixedIdentity> identity = std::make_shared<FixedIdentity>();
    Outside outside;
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    actio::App app;
    portus::Router router;

    Fixture() : app(prepare()), router(app.options.routes) {}
    actio::App prepare() {
        services->setting = settings({{"CONCORDIA_URL", "http://cc.test/"}, {"FRONTEND_URL", "http://localhost/"}});
        services->fetch = outside.fetch();
        pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
            if (query.sql.contains("FROM team_refs") && query.params.at(0) == "team") result.append({"1"});
        };
        auto assembled = actio::assembleApp("test", services);
        // The access area installs its own Identity while the application is put together.
        services->identity = identity;
        return assembled;
    }
    int put(const std::string& target) { return send(router, "PUT", target).status; }
};

void checkRegistration() {
    Fixture app;
    app.outside.answer = [&](const Outside::Request&) {
        require(app.pool->open == 0, "a connection was held during the lookup");
        return Outside::reply(200, R"({"template":{"call_name":"dots","title":"Dots"}})");
    };
    const auto saved = send(app.router, "PUT", "/api/teams/team/ai-members/some%2Fid");
    require(saved.status == 200 && saved.body == R"({"member":{"userId":"ai:dots","role":"ai","kind":"ai","callName":"dots",)"
        R"("teamId":"team","title":"Dots"}})", "registration response differs");
    require(app.outside.requests.front().url == "http://cc.test/v1/delegation/templates/some%2Fid", "lookup address differs");
    const auto insert = app.pool->matching("INSERT INTO team_members");
    require(insert.size() == 1 && insert.front().params.at(1) == "ai:dots" && insert.front().params.at(2) == "ai",
        "the submitted identifier was stored instead of Concordia's call_name");

    app.outside.answer = [](const Outside::Request&) { return Outside::reply(404, "{}"); };
    require(app.put("/api/teams/team/ai-members/dots") == 400, "missing template accepted");
    for (const auto& answer : {Outside::reply(500, "{}"), Outside::reply(200, "{"), Outside::reply(200, "[]"), Outside::reply(204, "")}) {
        app.outside.answer = [&](const Outside::Request&) { return answer; };
        require(app.put("/api/teams/team/ai-members/dots") == 502, "an unusable answer was read as a template");
    }
    app.outside.answer = [](const Outside::Request&) -> portus::FetchResponse { throw portus::FetchError("secret-host"); };
    const auto lost = send(app.router, "PUT", "/api/teams/team/ai-members/dots");
    require(lost.status == 502 && !lost.body.contains("secret-host"), "an unreachable Concordia leaked its address");
    app.services->setting = settings({});
    require(app.put("/api/teams/team/ai-members/dots") == 502, "an unset Concordia was read as a missing template");
    require(app.pool->matching("INSERT INTO team_members").size() == 1, "a refused registration was stored");
}

void checkOrder() {
    Fixture app;
    const auto asked = [&] { return app.outside.requests.size(); };
    require(app.put("/api/teams/missing/ai-members/a%20b") == 403, "the role was not checked first");
    require(app.put("/api/teams/team/ai-members/a%20b") == 400 && asked() == 0, "a malformed name reached Concordia");
    app.identity->principal = {"root", "", "", "admin", actio::Access::Token};
    require(app.put("/api/teams/missing/ai-members/a%20b") == 400 && app.put("/api/teams/missing/ai-members/dots") == 404
        && asked() == 0, "an administrator's checks differ");
    app.identity->principal = {"ai:dots", "", "", "general", actio::Access::Token};
    require(app.put("/api/teams/team/ai-members/dots") == 403, "an AI member acted as a leader");
    app.identity->principal = {};
    require(send(app.router, "DELETE", "/api/teams/team/ai-members/dots").status == 403, "an anonymous caller was admitted");
}

Json align(Json changes, const Json& current, const Json& input) {
    actio::alignTaskExecutor(changes, current, input);
    require(actio::contracts::task_executor.post(changes, current, input), "executor contract failed");
    return changes;
}

std::string rejection(const Json& changes, const Json& current, const Json& input) {
    try {
        align(changes, current, input);
    } catch (const actio::WriteError& error) {
        return error.what();
    }
    return {};
}

void checkExecutor() {
    const auto none = Json::object();
    const auto created = Json::object({{"teamId", "team"}, {"assigneeId", "ai:dots"}});
    const auto aligned = align(created, Json(), none);
    require(aligned.at("executorType") == "ai" && aligned.at("aiExecutor") == "dots", "AI assignee does not do the work");
    require(rejection(created, Json(), Json::object({{"executor_type", "human"}}))
        == "executor_type must be ai when assignee_id is an AI member", "human executor accepted for an AI assignee");
    require(rejection(created, Json(), Json::object({{"aiExecutor", "other"}}))
        == "ai_executor must be dots when assignee_id is that AI member", "another AI accepted for an AI assignee");
    require(align(created, Json(), Json::object({{"aiExecutor", Json()}})).at("aiExecutor") == "dots", "a cleared name stayed cleared");
    require(!align(Json::object({{"assigneeId", "ai:dots"}}), Json(), none).find("executorType"), "a personal task was aligned");

    const auto current = Json::object({{"teamId", "team"}, {"assigneeId", "ai:dots"}, {"executorType", "ai"}, {"aiExecutor", "dots"}});
    const auto back = Json::object({{"assigneeId", "alice"}});
    require(align(back, current, none).at("executorType") == "human" && align(back, current, none).at("aiExecutor").is_null(),
        "the work stayed with a former AI assignee");
    require(!align(back, current, Json::object({{"executorType", "ai"}})).find("executorType"), "a named executor was replaced");
    auto lent = current;
    lent.set("aiExecutor", "other");
    require(!align(back, lent, none).find("executorType"), "another AI's work was given back");
}

void checkNotifications() {
    using actio::team::Notification;
    using actio::team::aiOnlyReason;
    require(aiOnlyReason(std::vector<std::string>{"ai:a", "ai:b"}) == "recipient is an AI member (ai:a, ai:b); human notification was not sent"
        && !aiOnlyReason(std::vector<std::string>{"ai:a", "alice"}) && !aiOnlyReason({}), "recipient split differs");
    require(actio::contracts::ai_only_reason.post(aiOnlyReason(std::vector<std::string>{"ai:a"}), std::vector<std::string>{"ai:a"})
        && !actio::contracts::ai_only_reason.post(std::nullopt, std::vector<std::string>{"ai:a"}), "recipient contract differs");

    Fixture app;
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (query.params.at(5) != "duplicate") result.append({"id"});
    };
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    auto connection = app.pool->acquire(deadline);
    const std::vector<Notification> batch{
        {"task.assigned", "t1", "team", {"alice"}, "題", "本文", "one", {}},
        {"task.assigned", "t2", std::nullopt, {"ai:dots"}, "題", "本文", "two", {}},
        {"pm.reminder", std::nullopt, std::nullopt, {"alice"}, "題", "本文", "three", "/pm"},
        {"task.assigned", "t1", "team", {"alice"}, "題", "本文", "duplicate", {}}};
    require(actio::team::enqueueNotifications(*connection, deadline, batch) == 2, "queued count differs");
    const auto& rows = app.pool->queries;
    require(rows.at(0).params.at(4) == "concordia" && rows.at(0).params.at(7) == "pending" && !rows.at(0).params.at(8)
        && rows.at(0).params.at(6) == R"({"kind":"task-kanban","title":"題","body":"http://localhost/tasks/planning\n\n本文"})",
        "team notification differs");
    require(rows.at(1).params.at(4) == "memoria" && rows.at(1).params.at(7) == "skipped" && rows.at(1).params.at(8)
        && rows.at(1).params.at(6) == R"({"title":"題","body":"本文","url":"http://localhost/tasks","source":"actio","event":"task.assigned","task_id":"t2"})",
        "skipped notification differs");
    require(!rows.at(2).params.at(1) && rows.at(2).params.at(6)
        == R"({"title":"題","body":"本文","url":"http://localhost/pm","source":"actio","event":"pm.reminder"})", "linked notification differs");
    app.pool->answer = [](const ScriptedPool::Query&, portus::DbResult&) { throw portus::DbDisconnected("lost"); };
    actio::team::enqueueNotificationsSafely(*connection, deadline, batch);
}

void checkOutboxListing() {
    Fixture app;
    const auto get = [&](const std::string& target) { return send(app.router, "GET", target); };
    require(get("/api/tasks/notifications").status == 403, "the local owner read the outbox");
    app.identity->principal = {};
    require(get("/api/tasks/notifications").status == 401, "an anonymous caller read the outbox");
    app.identity->principal = {"root", "", "", "admin", actio::Access::Token};
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (query.sql.contains("FROM task_notifications")) result.append({R"({"id":"n1"})"});
    };
    require(get("/api/tasks/notifications").body == R"({"notifications":[{"id":"n1"}]})"
        && app.pool->queries.back().params.at(0) == "failed", "outbox listing differs");
    require(get("/api/tasks/notifications?status=skipped").status == 200 && app.pool->queries.back().params.at(0) == "skipped",
        "outbox filter differs");
    require(get("/api/tasks/notifications?status=").status == 400, "an unknown status was accepted");
}
}

int main() { return run({checkRegistration, checkOrder, checkExecutor, checkNotifications, checkOutboxListing}); }
