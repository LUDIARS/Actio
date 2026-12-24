// Domain: sprint-human-gates
#include "snapshot.hpp"
#include "db_time.hpp"
#include "engine.hpp"
#include "portus/crypto.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
constexpr std::string_view taskColumns = R"sql(SELECT t.id, t.team_id AS "teamId", t.title, t.description, t.requirements,
    t.status, t.priority, t.assignee_id AS "assigneeId", t.project_id AS "projectId",
    t.deadline::text AS deadline,
    t.estimated_minutes AS "estimatedMinutes", t.sprint_id AS "sprintId", t.category, t.executor_type AS "executorType",
    NULL AS "groupId", 0 AS position,
    t.updated_at::text AS "updatedAt",
    t.completion_evidence AS "completionEvidence"
    FROM tasks t WHERE t.sprint_id = $1 ORDER BY t.id)sql";
}

Json loadSprint(Gate& gate, const std::string& team, const std::string& id) {
    auto row = gate.one(R"sql(SELECT id, team_id AS "teamId", name, goal, starts_on AS "startsOn", ends_on AS "endsOn",
        original_ends_on AS "originalEndsOn", cadence_days AS "cadenceDays", buffer_ends_on AS "bufferEndsOn", status,
        capacity_minutes AS "capacityMinutes", revision FROM sprints WHERE team_id = $1 AND id = $2)sql", {team, id});
    if (!row) throw PlanError("スプリントが見つかりません", 404);
    return *std::move(row);
}

Json loadTasks(Gate& gate, const std::string& team, const std::string& id) {
    const auto rows = gate.all(taskColumns, {id}, " FOR UPDATE OF t");
    for (const auto& row : rows)
        if (row.at("teamId") != Json(team)) throw PlanError("スプリントの所属とタスクのチームが一致しません");
    auto tasks = Json::array();
    for (const auto& row : rows) {
        // The member order is part of the fingerprint, so keep the column order above.
        auto task = Json::object();
        for (const auto& [key, value] : row.members())
            if (key != "teamId") task.set(key, key == "deadline" || key == "updatedAt" ? epochSeconds(value) : value);
        if (const auto& evidence = row.at("completionEvidence"); !evidence.is_null() && !evidence.is_string())
            task.set("completionEvidence", evidence.dump());
        task.set("fingerprint", portus::hex(portus::sha256(task.dump())));
        tasks.push_back(std::move(task));
    }
    return tasks;
}

LoadedGate loadGate(Gate& gate, const std::string& team, const std::string& id) {
    const auto sprint = loadSprint(gate, team, id);
    auto row = gate.one(R"sql(SELECT team_id AS "teamId", sprint_id AS "sprintId", revision, state_json AS "stateJson",
        retrospective, next_sprint_id AS "nextSprintId" FROM sprint_gates WHERE team_id = $1 AND sprint_id = $2)sql", {team, id});
    if (!row) {
        if (sprint.at("status") == Json("closed"))
            throw PlanError("この終了済みスプリントにはフェーズ記録がありません");
        const auto state = readPhaseDocument([&] {
            return phase::initialState(id, sprint.at("status") == Json("active") ? "implementation" : "planning");
        }).dump();
        row = Json::object({{"teamId", team}, {"sprintId", id}, {"revision", 0}, {"stateJson", state},
                            {"retrospective", ""}, {"nextSprintId", nullptr}});
        gate.run("INSERT INTO sprint_gates(team_id, sprint_id, revision, state_json, retrospective, next_sprint_id) "
                 "VALUES ($1, $2, 0, $3, '', NULL)", {team, id, state});
    }
    auto tasks = loadTasks(gate, team, id);
    Json next;
    if (const auto& nextId = row->at("nextSprintId"); nextId.is_string() && !nextId.as_string().empty()) {
        auto nextSprint = loadSprint(gate, team, nextId.as_string());
        next = Json::object({{"sprint", std::move(nextSprint)}, {"tasks", loadTasks(gate, team, nextId.as_string())},
                             {"complete", true}});
    }
    auto state = readPhaseDocument([&] { return phase::parseState(Json::parse(row->at("stateJson").as_string())); });
    return {*row, std::move(state), Json::object({{"sprint", sprint}, {"tasks", std::move(tasks)}, {"complete", true},
        {"retrospective", row->at("retrospective")}, {"nextPlan", std::move(next)}})};
}
}
