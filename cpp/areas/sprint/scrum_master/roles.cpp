#include "roles.hpp"
#include <algorithm>
#include "../autonomous/loop.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"

namespace actio::sprint {
using portus::Json;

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
}
