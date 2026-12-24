// Domain: autonomous-sprint
#include "step.hpp"
#include <algorithm>
#include "../store/effects.hpp"
#include "../store/engine.hpp"
#include "planning_unicode.hpp"
#include "tasks.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:80115168 */
#include "../../contracts/advance_loop_contract.hpp" /* augur-inject:contract-predicate:435540c0 */

namespace actio::sprint {
using portus::Json;
namespace {
// The team opted in, so the loop approves what a person would, as soon as the rules allow it.
phase::Decision decideAutonomously(const Json& state, const Json& snapshot) {
    auto observed = observePhase(state, snapshot);
    const auto& phase = state.at("phase").as_string();
    if (observed.changed || state.at("held").as_bool() || phase == "implementation"
        || (phase == "retrospective" && trimPlanningInput(snapshot.at("retrospective").as_string()).empty())
        || (phase == "next_planning" && snapshot.at("nextPlan").is_null()))
        return observed;
    return decidePhase(state, snapshot, Json::object({{"action", "approve"}, {"expectedRevision", state.at("revision")},
        {"sourceFingerprint", state.at("sourceFingerprint")}, {"reason", "自律スプリントのポリシーに従い進行しました"}}));
}

std::string completionNotes(const Json& progress, const Moment& now) {
    const auto count = [&](const char* key) { return progress.at(key).dump(); };
    return "Actio の完了記録に基づく振り返り（" + now.iso + "）。対象 " + count("total") + " 件、完了 " + count("done")
        + " 件、取消 " + count("cancelled") + " 件、ブロック " + count("blocked") + " 件。";
}

struct Prepared {
    LoadedGate loaded;
    Json snapshot;
    phase::Decision decision;
};

Prepared prepare(Gate& gate, const Json& run, const Moment& now) {
    const auto& team = run.at("teamId").as_string();
    const auto& sprint = run.at("sprintId").as_string();
    auto loaded = loadGate(gate, team, sprint);
    auto snapshot = loaded.snapshot;
    Json plan;
    if (const auto next = nullable(run.at("nextSprintId")); next && !next->empty() && loaded.state.at("phase") == Json("next_planning")) {
        auto nextSprint = loadSprint(gate, team, *next);
        plan = Json::object({{"sprint", std::move(nextSprint)}, {"tasks", loadTasks(gate, team, *next)}, {"complete", true}});
    }
    snapshot.set("nextPlan", std::move(plan));
    if (loaded.state.at("phase") == Json("retrospective") && trimPlanningInput(snapshot.at("retrospective").as_string()).empty())
        snapshot.set("retrospective", completionNotes(summarizeLoopTasks(snapshot.at("tasks"), run, now), now));
    auto decision = decideAutonomously(loaded.state, snapshot);
    assertEffect(gate, team, sprint, decision.effect, nullable(snapshot.at("nextPlan").at("sprint").at("id")));
    if (decision.effect != "none")
        requireNoManualExecution(gate, team, decision.effect == "start_sprint" ? snapshot.at("tasks")
                                                                             : snapshot.at("nextPlan").at("tasks"));
    return {std::move(loaded), std::move(snapshot), std::move(decision)};
}

// While a task is claimed the loop only watches it.
void watchClaim(Gate& gate, const Json& run, const Moment& now) {
    const auto actor = loopActor(run);
    const auto snapshot = loadGate(gate, run.at("teamId").as_string(), run.at("sprintId").as_string()).snapshot;
    const auto& tasks = snapshot.at("tasks");
    const auto task = std::ranges::find_if(tasks.items(), [&](const Json& row) { return row.at("id") == run.at("taskId"); });
    if (task != tasks.items().end() && task->at("status") == Json("done")) {
        changeLoop(gate, run, Json::object({{"taskId", nullptr}, {"claimId", nullptr}, {"claimedAt", nullptr}, {"warning", nullptr}}),
                   "task_completed", actor, "Actio の完了を確認しました", now);
    } else if (task == tasks.items().end() || task->at("status") == Json("cancelled")) {
        changeLoop(gate, run, Json::object({{"status", "paused"}, {"warning", "scope_changed"}}), "scope_changed", actor,
                   "着手許可済みタスクの取消または移動を検出しました", now);
    } else {
        const auto progress = summarizeLoopTasks(tasks, run, now);
        const auto& stalled = progress.at("stalledTaskIds").items();
        if (std::ranges::find(stalled, task->at("id")) != stalled.end())
            warnLoop(gate, run, "task_stalled", now);
        else if (run.at("warning") == Json("task_stalled"))
            changeLoop(gate, run, Json::object({{"warning", nullptr}}), "progress_observed", actor, "タスクの更新を確認しました", now);
    }
}
}

bool canAdvanceLoop(std::string_view status, std::string_view effect, std::optional<Breaker> breaker) { return ::augur::invoke_observed(::augur::ContractSpec{"C-232", "aca771f1", "areas/sprint/terpsichore/autonomous/step.cpp:80"}, actio::contracts::advance_loop, [&]() -> bool { /* augur-inject:contract-wrap:aca771f1 */
    return status == "running" && (effect == "observe" || breaker == Breaker::Allowed);
}, status, effect, breaker); /* augur-inject:contract-end:aca771f1 */ }

std::string breakerWarning(Breaker verdict) { return verdict == Breaker::Open ? "breaker_open" : "breaker_unavailable"; }

void warnLoop(Gate& gate, const Json& run, const std::string& warning, const Moment& now) {
    if (run.at("warning") != Json(warning))
        changeLoop(gate, run, Json::object({{"warning", warning}}), warning, loopActor(run), warning, now);
}

std::optional<PermitRequest> stepPhase(Gate& gate, const Json& run, const Moment& now, const std::optional<Permit>& permit) {
    if (run.at("status") != Json("running")) return std::nullopt;
    if (!run.at("taskId").as_string().empty()) {
        watchClaim(gate, run, now);
        return std::nullopt;
    }
    std::optional<Prepared> prepared;
    try {
        prepared = prepare(gate, run, now);
    } catch (const PlanError&) {
        warnLoop(gate, run, "phase_blocked", now);
        return std::nullopt;
    }
    auto& [loaded, snapshot, decision] = *prepared;
    const std::string effect = decision.effect == "none" ? "observe" : decision.effect;
    if (effect != "observe") {
        PermitRequest request{effect, loaded.state.at("sourceFingerprint").as_string()};
        if (!permit || permit->request.effect != effect || permit->request.fingerprint != request.fingerprint) return request;
        if (permit->verdict != Breaker::Allowed) {
            warnLoop(gate, run, breakerWarning(permit->verdict), now);
            return std::nullopt;
        }
    } else if (permit) {
        return std::nullopt;  // A permission is only good for the start it was asked for.
    }
    if (!canAdvanceLoop(run.at("status").as_string(), effect, permit ? std::optional(permit->verdict) : std::nullopt)
        || !decision.changed) return std::nullopt;

    const auto before = loaded.state.at("phase").as_string();
    const auto after = decision.state.at("phase").as_string();
    if ((before == "retrospective" || before == "next_planning") && (after == "acceptance" || after == "implementation")) {
        snapshot.set("retrospective", "");
        snapshot.set("nextPlan", nullptr);
    }
    const auto& team = run.at("teamId").as_string();
    const auto& sprint = run.at("sprintId").as_string();
    const auto next = nullable(snapshot.at("nextPlan").at("sprint").at("id"));
    const auto actor = loopActor(run);
    applyEffect(gate, team, sprint, actor, decision.effect, next, now, EffectMode::Autonomous);
    if (decision.effect != "none") snapshot.set("sprint", loadGate(gate, team, sprint).snapshot.at("sprint"));
    const std::string action = decision.effect == "none" ? "autonomous_phase" : decision.effect;
    const std::string reason = after == before || decision.effect != "none"
        ? "スプリントの状態を更新しました" : "自律モードでフェーズを進行しました";
    persist(gate, loaded.row, decision.state, snapshot, {action, actor, reason, std::nullopt, Dialogue::Silent}, now);
    auto patch = Json::object();
    if (effect == "start_next_sprint" && next)
        patch = Json::object({{"sprintId", *next}, {"cycle", run.at("cycle").as_number() + 1}, {"nextSprintId", nullptr}});
    patch.set("warning", nullptr);
    changeLoop(gate, run, patch, action, actor, reason, now);
    return std::nullopt;
}
}
