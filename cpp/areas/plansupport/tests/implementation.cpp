// Domain: planning-support
// The review state of a Pf subject, and who may accept it.
#include "praeforma/implementation.hpp"
#include "contracts/align_executor_contract.hpp"
#include "contracts/implementation_state_contract.hpp"
#include "fakes.hpp"
#include "praeforma/routes.hpp"
#include "store/executor.hpp"

namespace {
using namespace actio::plansupport;
using fakes::require;
using portus::Json;
using Rows = std::vector<std::vector<std::optional<std::string>>>;

Json linked(const char* status, const char* revision, bool backlog) {
    return Json::object({{"id", status}, {"status", status}, {"specificationRevision", revision}, {"isBacklog", backlog}});
}

void checkState() {
    const auto subject = Json::object({{"revision", "r2"}});
    const auto state = [&](const Json& tasks, bool confirmed) {
        auto result = implementationState(subject, tasks, confirmed);
        require(actio::contracts::implementation_state.post(result, subject, tasks, confirmed), "state breaks its contract");
        return result;
    };
    require(state(Json::array(), true) == "unregistered", "no task");
    require(state(Json::array({linked("done", "r1", false)}), true) == "specification_changed", "an older revision");
    require(state(Json::array({linked("done", "r2", false), linked("open", "r1", false)}), true) == "in_progress", "open work");
    require(state(Json::array({linked("missing", "r2", true)}), true) == "returned", "a returned task that disappeared");
    require(state(Json::array({linked("done", "r2", true)}), false) == "awaiting_confirmation", "done without a person");
    require(state(Json::array({linked("done", "r2", true)}), true) == "completed", "accepted");
}

void checkExecutor() {
    const auto align = [](std::string_view assignee, std::string_view previous, const Executor& current) {
        auto result = alignExecutor(assignee, previous, current);
        require(actio::contracts::align_executor.post(result, assignee, previous, current), "executor breaks its contract");
        return result.type + '/' + result.ai.value_or("-");
    };
    require(align("ai:x", "", {}) == "ai/x" && align("person", "ai:x", {"ai", "x"}) == "human/-"
        && align("person", "ai:x", {"ai", "y"}) == "ai/y" && align("person", "other", {"ai", "x"}) == "ai/x"
        && align("ai:", "", {}) == "human/-", "executor differs");
}

void checkConfirmation() {
    fakes::Harness app([](actio::Area& area) { registerImplementationRoutes(area); });
    std::string role = "leader";
    app.pool->rules = {
        {"FROM team_refs", [](const fakes::Statement&) { return Rows{{"1"}}; }, {}},
        {"FROM team_members", [&](const fakes::Statement&) { return Rows{{role}}; }, {}},
        {"FROM pf_implementation_links", [](const fakes::Statement&) {
            return Rows{{R"({"id":"t","title":"T","status":"done","revision":1,"specificationRevision":"r","isBacklog":false})"}}; }, {}}};
    app.setting = [](const std::string& key) { return key == "PRAEFORMA_URL" ? "http://pf" : ""; };
    app.answer = [](const std::string&, const portus::FetchRequest&) {
        return fakes::json(Json::parse(R"({"projectId":"P","teamId":"team","subjects":[{"kind":"spec","id":"s","title":"S","revision":"r","description":""}]})"));
    };
    const std::string base = "/api/teams/team/planning/praeforma/projects/P/implementation";
    const auto list = [&] { return Json::parse(app.send("GET", base).body); };
    const auto confirm = [&](const std::string& fingerprint) {
        return app.send("POST", base + "/spec/s", Json::object({{"action", "confirm"}, {"fingerprint", fingerprint}, {"note", "ok"}}).dump());
    };
    const auto shown = list();
    const auto fingerprint = shown.at("items").items().front().at("fingerprint").as_string();
    require(shown.at("canConfirm") == Json(false), "the local owner may confirm");
    const auto asked = app.sent.size();
    require(confirm(fingerprint).status == 403 && app.sent.size() == asked, "the local owner confirmed");

    app.identity->principal = {"person", "Person", "", "general", actio::Access::Token};
    role = "member";
    require(list().at("canConfirm") == Json(false) && confirm(fingerprint).status == 403, "a member confirmed");
    role = "leader";
    require(list().at("canConfirm") == Json(true) && confirm("stale").status == 409, "a stale confirmation was accepted");
    require(app.pool->count("INSERT INTO pf_") == 0, "a refused confirmation wrote");
    app.pool->log.clear();
    require(confirm(fingerprint).status == 200, "a leader could not confirm");
    const auto& pool = *app.pool;
    require(pool.position("pg_advisory_xact_lock") < pool.position("LOCK TABLE tasks")
        && pool.position("LOCK TABLE tasks") < pool.position("FROM pf_implementation_links")
        && pool.log[pool.position("INSERT INTO pf_implementation_reviews")].params.at(6) == "person", "locks or the recorded person differ");
    app.identity->principal.id = "actio-local";
    require(list().at("canConfirm") == Json(false), "a token naming the local owner may confirm");
}
}

namespace {
void checkService() {
    fakes::Harness app([](actio::Area& area) { registerImplementationRoutes(area); });
    std::string role = "leader";
    app.pool->rules = {
        {"FROM api_clients", [](const fakes::Statement&) { return Rows{{Json::object({{"id", "row"}, {"userId", "owner"}, {"active", true},
            {"hash", "$2a$04$ABCDEFGHIJKLMNOPQRSTUupwqZNG6h9sGc/Q62Hm1aHwhEsPNU4nC"}, {"scopes", Json::array({"tasks"})}}).dump()}}; }, {}},
        {"FROM team_members", [&](const fakes::Statement&) { return Rows{{role}}; }, {}}};
    app.setting = [](const std::string& key) { return key == "PRAEFORMA_URL" ? "http://pf" : ""; };
    app.answer = [](const std::string&, const portus::FetchRequest&) {
        return fakes::json(Json::parse(R"({"projectId":"P","teamId":"team","subjects":[]})"));
    };
    std::string secret;
    for (int n = 0; n < 16; ++n) secret += "9f3c"; // a fixed test vector, not a credential
    const std::string path = "/api/teams/team/planning/praeforma/projects/P/implementation/service";
    const auto ask = [&](const std::string& given) {
        return app.send("GET", path, "", {{"X-API-Client-ID", "c"}, {"X-API-Client-Secret", given}, {"X-Decided-By", "person"}});
    };
    app.identity->principal = {"person", "Person", "", "admin", actio::Access::Token};
    require(app.send("GET", path).status == 401 && ask("x").status == 401 && app.sent.empty(), "a session replaced the API key");
    const auto shown = ask(secret);
    require(shown.status == 200 && Json::parse(shown.body).at("canConfirm") == Json(false), "a service may confirm");
    role = "ai";
    app.sent.clear();
    require(ask(secret).status == 403 && app.sent.empty(), "an AI member decided for the service");
}
}

int main() {
    return fakes::run("state", checkState) | fakes::run("executor", checkExecutor) | fakes::run("confirmation", checkConfirmation)
        | fakes::run("service", checkService);
}
