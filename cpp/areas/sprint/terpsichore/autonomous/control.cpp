// Domain: autonomous-sprint
#include "control.hpp"
#include <algorithm>
#include "../../scrum_master/roles.hpp"
#include "../../store/clients.hpp"
#include "../store/engine.hpp"
#include "../store/persist.hpp"
#include "portus/id.hpp"
#include "tasks.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
void requireOperator(Gate& gate, const std::string& team, const Operator& actor) {
    if (actor.admin) return;
    const auto member = gate.one("SELECT role FROM team_members WHERE team_id = $1 AND user_id = $2", {team, actor.id});
    if (!member || member->at("role") != Json("leader")) throw PlanError("このチームのリーダー権限がありません", 403);
}

void releaseClaim(Gate& gate, const Json& run, const std::string& action, const std::string& actor, const std::string& reason,
                  const Moment& now) {
    if (run.at("status") != Json("paused") || run.at("claimId").as_string().empty())
        throw PlanError("保留中の着手許可を確認してください");
    changeLoop(gate, run, Json::object({{"claimId", nullptr}, {"taskId", nullptr}, {"claimedAt", nullptr}, {"warning", nullptr}}),
               action, actor, reason, now);
}

// The gate as it looks when control changes hands: no notes and no plan carried over.
Json handover(Json snapshot) {
    snapshot.set("retrospective", "");
    snapshot.set("nextPlan", nullptr);
    return snapshot;
}

struct Ticket {
    std::string run;
    std::string fingerprint;
};

struct Claimed {
    Ticket ticket;
    std::optional<Claim> claim;
};

// Without a verdict this only prepares the ticket.
Claimed claimStep(Call& call, const std::string& team, const std::string& client, const Json& expectedRevision,
                  const std::string& taskId, const Ticket* prior, Breaker verdict) {
    return transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) -> Claimed {
        const Moment now;
        const auto run = getLoop(gate, team, client);
        requireRevision(run, expectedRevision);
        if (!clientActive(gate, client, autonomousScope)) throw PlanError("dots 管制クライアントが無効です", 403);
        if (run.at("status") != Json("running") || !run.at("claimId").as_string().empty())
            throw PlanError("進行中で着手許可が未発行のループを選んでください");
        const auto loaded = loadGate(gate, team, run.at("sprintId").as_string());
        if (loaded.state.at("held").as_bool() || loaded.state.at("phase") != Json("implementation")
            || loaded.snapshot.at("sprint").at("status") != Json("active"))
            throw PlanError("実装フェーズでのみ着手を許可します");
        const auto task = eligibleTask(gate, loaded.snapshot.at("tasks"), run, taskId);
        requireNoManualExecution(gate, team, Json::array({task}));
        Ticket ticket{run.at("id").as_string(), task.at("fingerprint").as_string()};
        if (!prior) return {std::move(ticket), std::nullopt};
        if (prior->run != ticket.run || prior->fingerprint != ticket.fingerprint)
            throw PlanError("照会中に対象タスクが変更されました");
        if (verdict != Breaker::Allowed) {
            warnLoop(gate, run, breakerWarning(verdict), now);
            return {std::move(ticket), Claim{verdict, {}}};
        }
        if (!canAdvanceLoop(run.at("status").as_string(), "claim_task", verdict)) throw PlanError("着手許可を発行できません");
        const auto id = portus::uuidv4();
        changeLoop(gate, run, Json::object({{"taskId", taskId}, {"claimId", id}, {"claimedAt", now.iso}, {"warning", nullptr}}),
                   "claim", "api-client:" + client, "着手を許可しました", now);
        return {std::move(ticket), Claim{verdict, id}};
    });
}

std::optional<PermitRequest> runStep(Call& call, const Json& candidate, const std::optional<Permit>& permit) {
    const auto& team = candidate.at("teamId").as_string();
    return transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) -> std::optional<PermitRequest> {
        const Moment now;
        const auto run = findLoop(gate, team);
        if (!run || run->at("id") != candidate.at("id") || run->at("revision") != candidate.at("revision")
            || run->at("status") != Json("running")) return std::nullopt;
        if (!clientActive(gate, run->at("clientId").as_string(), autonomousScope)) {
            changeLoop(gate, *run, Json::object({{"status", "paused"}, {"warning", "client_disabled"}}), "client_disabled",
                       loopActor(*run), "dots 管制クライアントが無効です", now);
            return std::nullopt;
        }
        return stepPhase(gate, *run, now, permit);
    });
}
}

Json readLoop(Call& call, const std::string& team, const std::optional<std::string>& client) {
    return transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) -> Json {
        const auto run = client ? std::optional(getLoop(gate, team, client)) : findLoop(gate, team);
        if (!run) return nullptr;
        const auto loaded = loadGate(gate, team, run->at("sprintId").as_string());
        auto view = Json::object();
        for (const auto& [key, value] : run->members())
            if (key != "clientId") view.set(key, value);
        view.set("phase", loaded.state.at("phase"));
        view.set("progress", summarizeLoopTasks(loaded.snapshot.at("tasks"), *run, Moment()));
        view.set("retrospective", loaded.snapshot.at("retrospective"));
        auto tasks = Json::array();
        if (client)
            for (const auto& task : loaded.snapshot.at("tasks").items())
                tasks.push_back(Json::object({{"id", task.at("id")}, {"projectId", task.at("projectId")},
                                              {"status", task.at("status")}, {"executorType", task.at("executorType")}}));
        view.set("tasks", std::move(tasks));
        return view;
    });
}

void enrollLoop(Call& call, const std::string& team, const std::string& sprint, const std::string& client,
                double stalledAfterMinutes, const Operator& actor) {
    transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) {
        const Moment now;
        requireOperator(gate, team, actor);
        if (findLoop(gate, team)) throw PlanError("このチームには自律スプリントが登録済みです");
        if (findScrumMaster(gate, team))
            throw PlanError("スクラムマスターを割り当てたチームは自律モードを併用できません。割当を外してください");
        const auto loaded = loadGate(gate, team, sprint);
        if (loaded.snapshot.at("sprint").at("status") != Json("planning") || loaded.state.at("held").as_bool()
            || loaded.state.at("phase") != Json("planning"))
            throw PlanError("保留されていない計画中のスプリントを選んでください");
        requireNoManualExecution(gate, team, loaded.snapshot.at("tasks"));
        const auto run = Json::object({{"id", portus::uuidv4()}, {"teamId", team}, {"sprintId", sprint}, {"clientId", client},
            {"status", "running"}, {"revision", 0}, {"cycle", 1}, {"stalledAfterMinutes", stalledAfterMinutes},
            {"nextSprintId", nullptr}, {"claimId", nullptr}, {"taskId", nullptr}, {"claimedAt", nullptr}, {"warning", nullptr}});
        gate.run("INSERT INTO autonomous_sprint_runs(id, team_id, sprint_id, client_id, status, revision, cycle, "
                 "stalled_after_minutes) VALUES ($1, $2, $3, $4, 'running', 0, 1, $5)",
                 {run.at("id").as_string(), team, sprint, client, run.at("stalledAfterMinutes").dump()});
        recordLoop(gate, run, "enroll", actor.id, "チームが自律モードを有効にしました", now);
        auto state = loaded.state;
        state.set("revision", state.at("revision").as_number() + 1);
        persist(gate, loaded.row, std::move(state), handover(loaded.snapshot),
                {"autonomous_enroll", actor.id, "自律モードに切り替えました", std::nullopt, Dialogue::Close}, now);
    });
}

void controlLoop(Call& call, const std::string& team, const std::string& client, const Json& input) {
    transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) {
        const Moment now;
        const auto run = getLoop(gate, team, client);
        requireRevision(run, input.at("expectedRevision"));
        const auto actor = "api-client:" + client;
        const auto& action = input.at("action").as_string();
        const auto& reason = input.at("reason").as_string();
        if (action == "policy") {
            if (const auto next = nullable(input.at("nextSprintId"))) {
                const auto current = loadSprint(gate, team, run.at("sprintId").as_string());
                const auto planned = loadSprint(gate, team, *next);
                if (planned.at("status") != Json("planning") || planned.at("id") == current.at("id")
                    || planned.at("startsOn").as_string() <= current.at("endsOn").as_string())
                    throw PlanError("現スプリントより後の同じチームの計画を選んでください");
            }
            changeLoop(gate, run, Json::object({{"nextSprintId", input.at("nextSprintId")},
                {"stalledAfterMinutes", input.at("stalledAfterMinutes")}}), action, actor, reason, now);
            return;
        }
        if (action == "reconcile") return releaseClaim(gate, run, action, actor, reason, now);
        const bool resume = action == "resume";
        if (resume && run.at("warning") == Json("scope_changed"))
            throw PlanError("対象変更を確認し、着手許可を照合してから再開してください");
        changeLoop(gate, run, Json::object({{"status", resume ? "running" : "paused"},
            {"warning", resume && run.at("warning") == Json("client_disabled") ? Json() : run.at("warning")}}),
            action, actor, reason, now);
    });
}

void manageLoop(Call& call, const std::string& team, const std::string& sprint, const Json& expectedRevision,
                const std::string& action, const std::string& reason, const Operator& actor) {
    transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) {
        const Moment now;
        requireOperator(gate, team, actor);
        auto run = getLoop(gate, team);
        if (run.at("sprintId") != Json(sprint)) throw PlanError("管理対象のスプリントが移行しました");
        requireRevision(run, expectedRevision);
        if (action == "pause") {
            changeLoop(gate, run, Json::object({{"status", "paused"}}), action, actor.id, reason, now);
            return;
        }
        if (action == "reconcile") return releaseClaim(gate, run, action, actor.id, reason, now);
        if (run.at("status") != Json("paused") || !run.at("claimId").as_string().empty())
            throw PlanError("保留し、着手許可を照合してから手動運用に戻してください");
        const auto loaded = loadGate(gate, team, sprint);
        auto state = readPhaseDocument([&] {
            return phase::initialState(sprint, loaded.snapshot.at("sprint").at("status") == Json("active") ? "implementation" : "planning");
        });
        state.set("revision", loaded.state.at("revision").as_number() + 1);
        persist(gate, loaded.row, std::move(state), handover(loaded.snapshot),
                {"autonomous_release", actor.id, reason, std::nullopt}, now);
        const auto id = run.at("id").as_string();
        run.set("revision", run.at("revision").as_number() + 1);
        recordLoop(gate, run, "release", actor.id, reason, now);
        gate.run("DELETE FROM autonomous_sprint_runs WHERE id = $1", {id});
    });
}

Claim claimTask(Call& call, const std::string& team, const std::string& client, const Json& expectedRevision,
                const std::string& task, portus::FetchCancelFlag cancel) {
    const auto prepared = claimStep(call, team, client, expectedRevision, task, nullptr, Breaker::Unavailable);
    const auto verdict = checkSprintBreaker(call, cancel);
    if (cancel && cancel->load()) throw portus::FetchCancelled();
    return claimStep(call, team, client, expectedRevision, task, &prepared.ticket, verdict).claim.value();
}

std::vector<Json> loopsToRun(Call& call) {
    return transact(call, {"autonomous-sprint-scan"}, TaskLock::None, [](Gate& gate) { return runningLoops(gate); });
}

void advanceLoop(Call& call, const Json& candidate) {
    const auto request = runStep(call, candidate, std::nullopt);
    if (!request) return;
    const auto verdict = checkSprintBreaker(call);
    // The process is ending: neither a start nor a warning is recorded, and the next start asks again.
    if (call.services.stopping()) throw portus::FetchCancelled();
    runStep(call, candidate, Permit{*request, verdict});
}
}
