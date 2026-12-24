// Domain: sprint-human-gates
#include "effects.hpp"
#include "engine.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
void requireNoOtherActive(Gate& gate, const std::string& team, const std::string& id) {
    if (gate.one("SELECT id FROM sprints WHERE team_id = $1 AND status = 'active' AND id <> $2", {team, id}))
        throw PlanError("別の進行中スプリントがあります");
}

LoadedGate requireNext(Gate& gate, const std::string& team, const std::optional<std::string>& next) {
    if (!next || next->empty()) throw PlanError("次計画を選択してください", 400);
    auto loaded = loadGate(gate, team, *next);
    if (loaded.state.at("held").as_bool() || loaded.state.at("phase") != Json("planning")
        || loaded.snapshot.at("sprint").at("status") != Json("planning"))
        throw PlanError("次スプリントは保留されていない計画中のものを選んでください");
    return loaded;
}

void activate(Gate& gate, const std::string& team, const std::string& id, const std::string& actor, const Moment& now) {
    gate.run("UPDATE sprints SET status = 'active', approved_by = $1, approved_at = $2, revision = revision + 1, "
             "updated_at = $2 WHERE team_id = $3 AND id = $4 AND status = 'planning'", {actor, now.iso, team, id});
}

Change nextStart(EffectMode mode, const std::string& actor) {
    switch (mode) {
    case EffectMode::Autonomous:
        return {"autonomous_next_start", actor, "自律スプリントのポリシーに従い開始しました", std::nullopt, Dialogue::Close};
    case EffectMode::ScrumMaster:
        return {"scrum_master_next_start", actor, "前スプリントの次計画としてスクラムマスターが承認しました", std::nullopt};
    case EffectMode::Manual:
        break;
    }
    return {"approved_next_start", actor, "前スプリントの次計画として人間が承認しました", std::nullopt};
}
}

void assertEffect(Gate& gate, const std::string& team, const std::string& id, std::string_view effect,
                  const std::optional<std::string>& next) {
    if (effect == "none") return;
    requireNoOtherActive(gate, team, id);
    if (effect == "start_next_sprint") requireNext(gate, team, next);
}

void applyEffect(Gate& gate, const std::string& team, const std::string& id, const std::string& actor,
                 std::string_view effect, const std::optional<std::string>& next, const Moment& now, EffectMode mode) {
    if (effect == "none") return;
    requireNoOtherActive(gate, team, id);
    if (effect == "start_sprint") return activate(gate, team, id, actor, now);
    const auto planned = requireNext(gate, team, next);
    // The current sprint's completion and the next scope were read under the same locks, so both flip together.
    gate.run("UPDATE sprints SET status = 'closed', revision = revision + 1, updated_at = $1 WHERE team_id = $2 AND id = $3",
             {now.iso, team, id});
    activate(gate, team, *next, actor, now);
    const auto started = loadGate(gate, team, *next);
    auto state = readPhaseDocument([&] { return phase::initialState(*next, "implementation"); });
    state.set("revision", planned.row.at("revision"));
    const auto observed = observePhase(state, started.snapshot);
    persist(gate, planned.row, observed.state, started.snapshot, nextStart(mode, actor), now);
}
}
