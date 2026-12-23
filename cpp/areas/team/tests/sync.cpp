// The Concordia caches: which answers are trusted, how a scope fails alone, and what a project change does to tasks.
#include "contracts/cc_project_bindings_contract.hpp"
#include "contracts/cc_project_parse_contract.hpp"
#include "contracts/cc_project_renames_contract.hpp"
#include "contracts/team_sync_scopes_contract.hpp"
#include "support.hpp"
#include "sync.hpp"

namespace {
using namespace team_test;
using namespace actio::team;

void checkTeamShapes() {
    const auto teams = parseCcTeams(Json::parse(R"({"teams":[{"id":"t","slug":"s","name":"n","repo_ids":["a","b/c","",4],
        "settings":{"lane":"local","repos":["https://x"],"repo_ids":["old"],"subsidiary_id":"fake"}}]})"));
    require(teams && teams->size() == 1 && teams->front().ccSettings.dump() == R"({"lane":"local","repo_ids":["a"]})",
        "team settings kept a repository address or a submitted scope");
    const auto fallback = parseCcTeams(Json::parse(R"({"teams":[{"id":"t","slug":"s","name":"n","repo_ids":null,"settings":{"repo_ids":["x"]}}]})"));
    require(fallback && fallback->front().ccSettings.dump() == R"({"repo_ids":["x"]})", "repository ids fallback differs");
    for (const auto* text : {"null", "[]", "{}", R"({"teams":{}})", R"({"teams":[1]})", R"({"teams":[{"id":"t","slug":"","name":"n"}]})",
                             R"({"teams":[{"id":"t","slug":"s","name":"n"},{"slug":"s","name":"n"}]})",
                             R"({"teams":[{"id":"t","slug":"s","name":"n","settings":null}]})"})
        require(!parseCcTeams(Json::parse(text)), "a malformed team list was accepted");
}

std::vector<CcProject> projects(std::initializer_list<CcProject> list) { return list; }

// The cases of tests/unit/cc-project-plan.test.ts.
void checkProjectPlans() {
    const auto renames = [](const std::vector<CcProject>& input) {
        std::string text;
        const auto planned = planProjectRenames(input);
        require(actio::contracts::cc_project_renames.post(planned, input), "rename contract failed");
        for (const auto& [from, to] : planned) text += from + '>' + to + ' ';
        return text;
    };
    require(renames(projects({{"LP", "", {}, {"LwP"}}, {"At", "", {}, {}}})) == "LwP>LP ", "rename differs");
    require(renames(projects({{"LP", "", {}, {"Lp", "LwP"}}, {"Lp", "", {}, {}}})) == "LwP>LP ", "a registered code was reassigned");
    require(renames(projects({{"A", "", {}, {"Old"}}, {"B", "", {}, {"Old"}}})) == "Old>A ", "a code was claimed twice");

    const ProjectTeams previous{{"Cc", {}}, {"At", {"t1"}}, {"Cr", {"t1"}}, {"Mm", {"t1"}}};
    const auto input = projects({{"Cc", "", {"t1"}, {}}, {"At", "", {"t1"}, {}}, {"Cr", "", {"t1", "t2"}, {}}, {"Mm", "", {}, {}}, {"New", "", {"t3"}, {}}});
    const auto bindings = planTeamBindings(input, previous);
    require(bindings.size() == 2 && bindings[0].code == "Cc" && bindings[0].teamId == "t1" && bindings[1].code == "New"
        && bindings[1].teamId == "t3" && actio::contracts::cc_project_bindings.post(bindings, input, previous), "team bindings differ");
    require(!actio::contracts::cc_project_bindings.post({{"At", "t1"}}, input, previous), "contract accepts an unchanged project");

    const auto payload = Json::parse(R"({"entries":[{"code":"LP","project":"P","teams":[{"id":"a"},{"id":"a"}],"renamed_from":["LwP","LP","bad code",3,"LwP"]},
        {"code":"At","project":"A","renamed_from":"Old"},{"code":"X","project":"X","renamed_from":{"a":1}}]})");
    const auto parsed = parseCcProjects(payload);
    require(parsed && parsed->size() == 3 && (*parsed)[0].teamIds == std::vector<std::string>{"a"}
        && (*parsed)[0].renamedFrom == std::vector<std::string>{"LwP"} && (*parsed)[1].renamedFrom == std::vector<std::string>{"Old"}
        && (*parsed)[2].renamedFrom.empty() && actio::contracts::cc_project_parse.post(parsed, payload), "project list differs");
    for (const auto* text : {"null", R"({"entries":{}})", R"({"entries":[{"code":"a b","project":"P"}]})", R"({"entries":[{"code":"A","project":""}]})",
                             R"({"entries":[{"code":"A","project":"P","teams":null}]})", R"({"entries":[{"code":"A","project":"P","teams":[{}]}]})"})
        require(!parseCcProjects(Json::parse(text)), "a malformed project list was accepted");
}

struct Fixture {
    std::shared_ptr<ScriptedPool> pool = std::make_shared<ScriptedPool>();
    Outside outside;
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    actio::Call call{*services, {}, std::chrono::steady_clock::now() + std::chrono::seconds(5)};

    explicit Fixture(std::string subsidiaries) {
        services->setting = settings({{"CONCORDIA_URL", "http://cc.test/"}, {"ACTIO_CC_SUBSIDIARY_IDS", std::move(subsidiaries)}});
        services->fetch = outside.fetch();
    }
};

void checkScopes() {
    Fixture app(" one, down ,one,,lost,bad,full,a b~(c)*'!");
    app.outside.answer = [&](const Outside::Request& request) {
        require(app.pool->open == 0, "a connection was held while waiting for Concordia");
        if (request.url.ends_with("=down")) return Outside::reply(503, "{}");
        if (request.url.ends_with("=lost")) throw portus::FetchError("secret-host");
        if (request.url.ends_with("=bad")) return Outside::reply(200, "<html>");
        const auto id = request.url.ends_with("=full") ? "refused" : "team";
        return Outside::reply(200, Json::object({{"teams", Json::array({Json::object({{"id", id}, {"slug", "s"}, {"name", "n"},
            {"settings", Json::object({{"subsidiary_id", "fake"}})}})})}}).dump());
    };
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult&) {
        if (query.params.at(0) == "refused") throw portus::DbDisconnected("lost");
    };
    const auto scopes = configuredScopes(*app.services);
    const auto results = syncTeamScopes(app.call, "http://cc.test", scopes);
    std::string outcome;
    for (const auto& result : results) outcome += result.scope.value_or("-") + ':' + (result.failure.empty() ? "ok" : result.failure) + ' ';
    require(outcome == "-:ok one:ok down:unreachable lost:unreachable bad:malformed full:persistence a b~(c)*'!:ok ", "scope results differ");
    require(actio::contracts::team_sync_scopes.post(results, app.call, "", scopes), "scope contract failed");
    require(app.outside.requests.front().url == "http://cc.test/v1/teams"
        && app.outside.requests.back().url == "http://cc.test/v1/teams?subsidiary_id=a+b%7E%28c%29*%27%21", "scope address differs");
    const auto stored = app.pool->matching("INSERT INTO team_refs");
    require(stored.at(0).params.at(3) == R"({"repo_ids":[]})" && stored.at(1).params.at(3) == R"({"repo_ids":[],"subsidiary_id":"one"})",
        "the stored scope is not the one that was asked");
    require(stored.at(0).params.at(4)->starts_with(R"({"input_mode":"minimal")") && !stored.at(0).sql.contains("settings = EXCLUDED.settings, "),
        "a new team lacks Actio's defaults");
}

void checkProjects() {
    Fixture app("");
    app.outside.answer = [](const Outside::Request&) {
        return Outside::reply(200, R"({"entries":[{"code":"New","project":"P","repo_path":"/secret","teams":[{"id":"t"}],"renamed_from":"Old"}]})");
    };
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (query.sql.starts_with("SELECT code")) result.append({"Old", "[]"});
        if (query.sql.starts_with("UPDATE tasks")) result.set_affected_rows(2);
    };
    const auto result = syncProjects(app.call, "http://cc.test");
    require(result.failure.empty() && result.synced == 1 && result.renamedTasks == 2 && result.boundTasks == 2, "project sync result differs");
    const auto& queries = app.pool->queries;
    require(queries.size() == 5 && queries[1].params.at(0) == "Old" && queries[1].params.at(1) == "New" && queries[2].sql.contains("sprint_id IS NULL")
        && queries[3].sql.contains("INSERT INTO project_refs") && queries[4].sql.contains("NOT LIKE 'local:%'")
        && queries[4].params.at(1) == R"(["New"])", "project sync order differs");
    for (const auto& query : queries) for (const auto& value : query.params) require(!value || !value->contains("secret"), "a repository path was stored");
    app.outside.answer = [](const Outside::Request&) { return Outside::reply(200, "{}"); };
    require(syncProjects(app.call, "http://cc.test").failure == "malformed" && queries.size() == 5, "a malformed list changed the cache");
    app.services->setting = settings({});
    runTeamSync(app.call);
    require(app.outside.requests.size() == 2, "an unset Concordia was asked");
}
}

int main() { return run({checkTeamShapes, checkProjectPlans, checkScopes, checkProjects}); }
