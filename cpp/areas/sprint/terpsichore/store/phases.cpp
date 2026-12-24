// Domain: sprint-human-gates
#include "phases.hpp"
#include "../../autonomous/loop.hpp"
#include "effects.hpp"
#include "engine.hpp"
#include "portus/crypto.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
constexpr std::string_view storeEvent = "INSERT INTO sprint_gate_events(event_id, team_id, sprint_id, request_hash, outcome, "
    "reason, created_at) VALUES ($1, $2, $3, $4, $5, $6, $7)";

void requireLeader(Gate& gate, const std::string& team, const std::string& actor) {
    const auto member = gate.one("SELECT role FROM team_members WHERE team_id = $1 AND user_id = $2", {team, actor});
    if (!member || member->at("role") != Json("leader")) throw PlanError("このチームのリーダー権限がありません", 400);
}

std::optional<Outcome> findOutcome(Gate& gate, const std::string& eventId) {
    const auto row = gate.one("SELECT outcome, reason FROM sprint_gate_events WHERE event_id = $1", {eventId});
    if (!row) return std::nullopt;
    return Outcome{row->at("outcome").as_string(), row->at("reason").as_string()};
}

Json readView(Gate& gate, const std::string& team, const std::string& id) {
    const Moment now;
    auto loaded = loadGate(gate, team, id);
    const auto loop = findLoop(gate, team);
    const bool autonomous = loop && loop->at("sprintId") == Json(id);
    if (!autonomous && loaded.snapshot.at("sprint").at("status") != Json("closed")) {
        const auto decision = observePhase(loaded.state, loaded.snapshot);
        if (decision.changed) {
            persist(gate, loaded.row, decision.state, loaded.snapshot, {"observe", std::nullopt, decision.reason, std::nullopt}, now);
            loaded = loadGate(gate, team, id);
        }
    }
    // Revisions rise with every row, so the event ID only makes the paging order total.
    auto history = gate.all(R"sql(SELECT event_id AS "eventId", action, actor_id AS "actorId", reason, phase, revision,
        created_at AS "createdAt" FROM sprint_gate_history WHERE team_id = $1 AND sprint_id = $2
        ORDER BY revision DESC, event_id)sql", {team, id});
    const auto delivery = gate.one(R"sql(SELECT status, thread_url AS "threadUrl", last_error AS "lastError"
        FROM sprint_gate_outbox WHERE team_id = $1 AND sprint_id = $2)sql", {team, id});
    auto view = std::move(loaded.snapshot);
    view.set("state", std::move(loaded.state));
    view.set("nextSprintId", loaded.row.at("nextSprintId"));
    view.set("history", std::move(history));
    view.set("delivery", delivery ? *delivery
        : Json::object({{"status", "pending"}, {"threadUrl", nullptr}, {"lastError", nullptr}}));
    if (autonomous) view.set("autonomous", true);
    return view;
}

struct Prepared {
    LoadedGate loaded;
    phase::Decision decision;
    std::optional<std::string> next;
};

// Everything that can refuse a judgement before the first business write.
Prepared prepareDecision(Gate& gate, const std::string& team, const std::string& id, const std::string& actor,
                         const Json& input, bool leaderOnly) {
    if (leaderOnly) requireLeader(gate, team, actor);
    requireManualSprint(gate, team, id);
    auto loaded = loadGate(gate, team, id);
    if (loaded.snapshot.at("sprint").at("status") == Json("closed"))
        throw PlanError("このスプリントはすでに終了しています");
    auto command = Json::object();
    for (const auto& [key, value] : input.members())
        if (key != "eventId") command.set(key, value);
    auto decision = decidePhase(loaded.state, loaded.snapshot, command);
    auto next = nullable(loaded.row.at("nextSprintId"));
    if (decision.effect == "start_next_sprint" && next) requireManualSprint(gate, team, *next);
    assertEffect(gate, team, id, decision.effect, next);
    return {std::move(loaded), std::move(decision), std::move(next)};
}
}

Json viewPhase(Call& call, const std::string& team, const std::string& sprint) {
    return transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) { return readView(gate, team, sprint); });
}

Json changeContext(Call& call, const std::string& team, const std::string& sprint, const std::string& actor,
                   const Json& input, bool leaderOnly, const Delegation* delegation) {
    transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) {
        const Moment now;
        if (delegation) delegation->authorize(gate);
        if (leaderOnly) requireLeader(gate, team, actor);
        requireManualSprint(gate, team, sprint);
        const auto current = loadGate(gate, team, sprint);
        if (current.snapshot.at("sprint").at("status") == Json("closed"))
            throw PlanError("終了したスプリントは変更できません");
        const auto& expected = input.at("sourceFingerprint");
        if (current.state.at("revision") != input.at("expectedRevision") || current.state.at("sourceFingerprint") != expected
            || Json(readPhaseDocument([&] { return phase::fingerprint(current.snapshot); })) != expected)
            throw PlanError("対象が変更されています。再読み込みしてください");
        auto snapshot = current.snapshot;
        snapshot.set("retrospective", input.at("retrospective"));
        Json plan;
        if (const auto next = nullable(input.at("nextSprintId"))) {
            if (*next == sprint) throw PlanError("別の次スプリントを選んでください", 400);
            const auto loaded = loadGate(gate, team, *next);
            if (loaded.snapshot.at("sprint").at("status") != Json("planning"))
                throw PlanError("計画中の次スプリントを選んでください", 400);
            plan = Json::object({{"sprint", loaded.snapshot.at("sprint")}, {"tasks", loaded.snapshot.at("tasks")}, {"complete", true}});
        }
        snapshot.set("nextPlan", std::move(plan));
        const auto decision = observePhase(current.state, snapshot);
        if (!decision.changed) return;
        if (delegation)
            delegation->permit(gate, sprint, {"context", "none", current.state.at("held").as_bool(), std::nullopt});
        persist(gate, current.row, decision.state, snapshot, {"context", actor, input.at("reason").as_string(), std::nullopt}, now);
    });
    return viewPhase(call, team, sprint);
}

Outcome decidePhaseOnce(Call& call, const std::string& team, const std::string& sprint, const std::string& actor,
                        const Json& input, bool leaderOnly, const Delegation* delegation) {
    const auto requestHash = portus::hex(portus::sha256(
        Json::object({{"teamId", team}, {"id", sprint}, {"actor", actor}, {"input", input}}).dump()));
    const auto& eventId = input.at("eventId").as_string();
    return transact(call, {team}, TaskLock::Exclusive, [&](Gate& gate) -> Outcome {
        const Moment now;
        // A delegate that lost its role does not even get a stored answer.
        if (delegation) delegation->authorize(gate);
        if (const auto stored = gate.one(R"sql(SELECT request_hash AS "requestHash", outcome, reason
                FROM sprint_gate_events WHERE event_id = $1)sql", {eventId})) {
            if (stored->at("requestHash") != Json(requestHash)) throw PlanError("同じ回答IDが別の内容で使われています");
            return {stored->at("outcome").as_string(), stored->at("reason").as_string()};
        }
        Outcome outcome;
        std::optional<Prepared> prepared;
        try {
            prepared = prepareDecision(gate, team, sprint, actor, input, leaderOnly);
        } catch (const PlanError& refused) {
            outcome = {"rejected", refused.what()};
        }
        if (prepared) {
            // From the first write on, any failure rolls the whole transaction back.
            const auto& [loaded, decision, next] = *prepared;
            const auto& action = input.at("action").as_string();
            if (delegation)
                delegation->permit(gate, sprint, {action, decision.effect, loaded.state.at("held").as_bool(), eventId});
            applyEffect(gate, team, sprint, actor, decision.effect, next, now,
                        delegation ? EffectMode::ScrumMaster : EffectMode::Manual);
            const auto after = loadGate(gate, team, sprint);
            persist(gate, loaded.row, decision.state, after.snapshot,
                    {action, actor, input.at("reason").as_string(), eventId}, now);
            outcome = {"applied", delegation ? "スクラムマスターの判断を反映しました" : "人間の判断を反映しました"};
        }
        gate.run(storeEvent, {eventId, team, sprint, requestHash, outcome.outcome, outcome.reason, now.iso});
        return outcome;
    });
}

std::optional<Outcome> eventOutcome(Call& call, const std::string& eventId) {
    return transact(call, {"events"}, TaskLock::None, [&](Gate& gate) { return findOutcome(gate, eventId); });
}

Outcome rejectExternal(Call& call, const std::string& team, const std::string& sprint, const std::string& eventId,
                       const std::string& reason) {
    return transact(call, {team}, TaskLock::None, [&](Gate& gate) {
        const Moment now;
        gate.run(std::string(storeEvent) + " ON CONFLICT(event_id) DO NOTHING",
                 {eventId, team, sprint, "identity-unavailable", "rejected", reason, now.iso});
        return findOutcome(gate, eventId).value();
    });
}

std::vector<Candidate> observedSprints(Call& call) {
    const auto rows = transact(call, {"scan"}, TaskLock::None, [](Gate& gate) {
        return gate.all(R"sql(SELECT team_id AS "teamId", id FROM sprints WHERE status <> 'closed' AND NOT EXISTS (
            SELECT 1 FROM autonomous_sprint_runs r WHERE r.team_id = sprints.team_id AND r.sprint_id = sprints.id)
            ORDER BY team_id, id)sql", {});
    });
    std::vector<Candidate> result;
    for (const auto& row : rows) result.push_back({row.at("teamId").as_string(), row.at("id").as_string()});
    return result;
}

std::vector<Json> outboxRows(Call& call) {
    return transact(call, {"outbox"}, TaskLock::None, [](Gate& gate) {
        return gate.all(R"sql(SELECT o.team_id AS "teamId", o.sprint_id AS "sprintId", o.revision,
            o.thread_url AS "threadUrl"
            FROM sprint_gate_outbox o JOIN sprints s ON s.id = o.sprint_id AND s.team_id = o.team_id
            ORDER BY o.team_id, o.sprint_id)sql", {});
    });
}

std::optional<std::string> outboxPayload(Call& call, const Json& row) {
    return transact(call, {"outbox"}, TaskLock::None, [&](Gate& gate) -> std::optional<std::string> {
        const auto stored = gate.one(R"sql(SELECT payload_json AS "payloadJson" FROM sprint_gate_outbox
            WHERE team_id = $1 AND sprint_id = $2 AND revision = $3)sql",
            {row.at("teamId").as_string(), row.at("sprintId").as_string(), row.at("revision").dump()});
        if (!stored) return std::nullopt;
        return stored->at("payloadJson").as_string();
    });
}

void recordDelivery(Call& call, const Json& row, const std::string& status, const std::optional<std::string>& threadUrl,
                    const std::optional<std::string>& lastError) {
    const auto& team = row.at("teamId").as_string();
    transact(call, {team}, TaskLock::None, [&](Gate& gate) {
        gate.run("UPDATE sprint_gate_outbox SET status = $1, thread_url = $2, last_error = $3 "
                 "WHERE team_id = $4 AND sprint_id = $5 AND revision = $6",
                 {status, threadUrl, lastError, team, row.at("sprintId").as_string(), row.at("revision").dump()});
    });
}
}
