// Domain: sprint-human-gates
#include "roles.hpp"
#include <algorithm>
#include "../autonomous/loop.hpp"
#include "../store/clients.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
void requireRole(Gate& gate, const std::string& team, const Delegate& delegate) {
    // Keep the assignment and the credentials in place until the decision commits.
    const auto assignment = findScrumMaster(gate, team, " FOR SHARE");
    if (!assignment || nullable(assignment->at("clientId")) != delegate.client)
        throw PlanError("このチームのスクラムマスターに割り当てられていません", 403);
    if (delegate.client && !clientActive(gate, *delegate.client, scrumMasterScope))
        throw PlanError("スクラムマスター用の API クライアントが無効です", 403);
}

bool heldByPerson(Gate& gate, const std::string& team, const std::string& sprint) {
    const auto hold = gate.one(R"sql(SELECT actor_id AS "actorId" FROM sprint_gate_history
        WHERE team_id = $1 AND sprint_id = $2 AND action = 'hold' ORDER BY revision DESC)sql", {team, sprint});
    return !hold || hold->at("actorId") != Json(scrumMasterActor);
}
}

std::optional<std::string> aiSessionActor(const std::optional<std::string>& session) {
    const auto allowed = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    };
    if (!session || session->empty() || session->size() > 128 || !std::ranges::all_of(*session, allowed))
        return std::nullopt;
    return "ai-session:" + *session;
}

std::optional<Json> findScrumMaster(Gate& gate, std::string_view team, std::string_view lock) {
    return gate.one(R"sql(SELECT holder, client_id AS "clientId", assigned_by AS "assignedBy",
        assigned_at AS "assignedAt" FROM sprint_scrum_masters WHERE team_id = $1)sql", {std::string(team)}, lock);
}

void recordScrumMaster(Gate& gate, std::string_view team, const std::optional<std::string>& sprint,
                       std::string_view action, std::string_view actor, const std::optional<std::string>& gateEvent,
                       const std::string& now) {
    gate.run(R"sql(INSERT INTO sprint_scrum_master_events(id, team_id, sprint_id, action, actor_id, gate_event_id, created_at)
        VALUES ($1, $2, $3, $4, $5, $6, $7))sql",
        {portus::uuidv4(), std::string(team), sprint, std::string(action), std::string(actor), gateEvent, now});
}

std::optional<Json> readScrumMaster(Call& call, const std::string& team) {
    return transact(call, {team}, TaskLock::None, [&](Gate& gate) { return findScrumMaster(gate, team); });
}

void assignScrumMaster(Call& call, const std::string& team, const std::optional<std::string>& client,
                       const std::string& actor) {
    const auto now = portus::iso_time(portus::now_ms());
    transact(call, {team}, TaskLock::None, [&](Gate& gate) {
        if (findLoop(gate, team))
            throw PlanError("自律モードのチームには割り当てられません。手動運用に戻してください");
        gate.run(R"sql(INSERT INTO sprint_scrum_masters(team_id, holder, client_id, assigned_by, assigned_at)
            VALUES ($1, $2, $3, $4, $5)
            ON CONFLICT(team_id) DO UPDATE SET holder = excluded.holder, client_id = excluded.client_id,
                assigned_by = excluded.assigned_by, assigned_at = excluded.assigned_at)sql",
            {team, std::string(scrumMasterHolder), client, actor, now});
        recordScrumMaster(gate, team, std::nullopt, "assign", actor, std::nullopt, now);
    });
}

void removeScrumMaster(Call& call, const std::string& team, const std::string& actor) {
    const auto now = portus::iso_time(portus::now_ms());
    transact(call, {team}, TaskLock::None, [&](Gate& gate) {
        if (!findScrumMaster(gate, team)) throw PlanError("スクラムマスターは割り当てられていません", 404);
        gate.run("DELETE FROM sprint_scrum_masters WHERE team_id = $1", {team});
        recordScrumMaster(gate, team, std::nullopt, "remove", actor, std::nullopt, now);
    });
}

void verifyScrumMaster(Call& call, const std::string& team, const Delegate& delegate) {
    transact(call, {team}, TaskLock::None, [&](Gate& gate) { requireRole(gate, team, delegate); });
}

Delegation scrumMasterDelegation(const std::string& team, const Delegate& delegate, bool startPermitted) {
    return {
        [=](Gate& gate) { requireRole(gate, team, delegate); },
        [=](Gate& gate, const std::string& sprint, const DelegatedChange& change) {
            if (change.held && heldByPerson(gate, team, sprint))
                throw PlanError("人が保留したスプリントはスクラムマスターが操作できません。人の保留解除を待ってください");
            if (change.effect != "none" && !startPermitted)
                throw PlanError("Concordia の許可を確認していないため開始できません。最新の状態を読み直してください");
            recordScrumMaster(gate, team, sprint, change.action, delegate.actor, change.eventId, Moment().iso);
        }};
}

void recordBlockedStart(Call& call, const std::string& team, const std::string& sprint, std::string_view verdict,
                        const std::string& actor) {
    transact(call, {team}, TaskLock::None, [&](Gate& gate) {
        recordScrumMaster(gate, team, sprint, "breaker_" + std::string(verdict), actor, std::nullopt, Moment().iso);
    });
}
}
