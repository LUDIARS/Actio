// Domain: autonomous-sprint
#include "loop.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:2e8f93e0 */
#include "../contracts/loop_owner_contract.hpp" /* augur-inject:contract-predicate:7e68b40e */

namespace actio::sprint {
using portus::Json;
namespace {
const std::string selectLoop = R"sql(SELECT id, team_id AS "teamId", sprint_id AS "sprintId", client_id AS "clientId",
    status, revision, cycle, stalled_after_minutes AS "stalledAfterMinutes", next_sprint_id AS "nextSprintId",
    claim_id AS "claimId", task_id AS "taskId", claimed_at AS "claimedAt", warning FROM autonomous_sprint_runs)sql";
}

std::optional<Json> findLoop(Gate& gate, std::string_view team) {
    return gate.one(selectLoop + " WHERE team_id = $1", {std::string(team)});
}

std::vector<Json> runningLoops(Gate& gate) {
    return gate.all(selectLoop + " WHERE status = 'running' ORDER BY team_id", {});
}

bool ownsLoop(const std::optional<std::string>& client, std::string_view bound) { return ::augur::invoke_observed(::augur::ContractSpec{"C-233", "f7ef53e8", "areas/sprint/autonomous/loop.cpp:20"}, actio::contracts::loop_owner, [&]() -> bool { /* augur-inject:contract-wrap:f7ef53e8 */
    return client && !client->empty() && *client == bound;
}, client, bound); /* augur-inject:contract-end:f7ef53e8 */ }

Json getLoop(Gate& gate, std::string_view team, const std::optional<std::string>& client) {
    auto run = findLoop(gate, team);
    if (!run || (client && !ownsLoop(client, run->at("clientId").as_string())))
        throw PlanError("このチームの自律スプリントが見つかりません", 404);
    return *std::move(run);
}

void requireManualSprint(Gate& gate, std::string_view team, std::string_view sprint) {
    const auto run = findLoop(gate, team);
    if (run && run->at("sprintId") == Json(sprint)) throw PlanError("このスプリントは自律モードで管理されています");
}

void requireRevision(const Json& run, const Json& expected) {
    if (run.at("revision") != expected) throw PlanError("自律スプリントの最新版を読み直してください");
}

void recordLoop(Gate& gate, const Json& run, std::string_view action, const std::string& actor, const std::string& reason,
                const Moment& now) {
    // The log is history, not configuration: it leaves out which API client was bound.
    auto state = Json::object();
    for (const auto& [key, value] : run.members())
        if (key != "clientId") state.set(key, value);
    gate.run("INSERT INTO autonomous_sprint_events(run_id, revision, team_id, sprint_id, action, actor_id, reason, "
             "state_json, created_at) VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9)",
             {run.at("id").as_string(), run.at("revision").dump(), run.at("teamId").as_string(),
              run.at("sprintId").as_string(), std::string(action), actor, reason, state.dump(), now.iso});
}

Json changeLoop(Gate& gate, Json run, const Json& patch, std::string_view action, const std::string& actor,
                const std::string& reason, const Moment& now) {
    const auto prior = run.at("revision");
    for (const auto& [key, value] : patch.members()) run.set(key, value);
    run.set("revision", prior.as_number() + 1);
    if (!gate.changed("UPDATE autonomous_sprint_runs SET sprint_id = $1, status = $2, revision = $3, cycle = $4, "
                      "stalled_after_minutes = $5, next_sprint_id = $6, claim_id = $7, task_id = $8, claimed_at = $9, "
                      "warning = $10 WHERE id = $11 AND revision = $12 RETURNING id",
            {nullable(run.at("sprintId")), nullable(run.at("status")), nullable(run.at("revision")), nullable(run.at("cycle")),
             nullable(run.at("stalledAfterMinutes")), nullable(run.at("nextSprintId")), nullable(run.at("claimId")),
             nullable(run.at("taskId")), nullable(run.at("claimedAt")), nullable(run.at("warning")),
             run.at("id").as_string(), prior.dump()}))
        throw PlanError("自律スプリントの状態が変更されました");
    recordLoop(gate, run, action, actor, reason, now);
    return run;
}

std::string loopActor(const Json& run) { return "autonomous-sprint:" + run.at("id").as_string(); }
}
