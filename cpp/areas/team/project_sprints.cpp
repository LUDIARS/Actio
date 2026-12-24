// Domain: team-management
#include "project_sprints.hpp"
#include <algorithm>
#include <optional>
#include "backlog_rows.hpp"
#include "json_query.hpp"
#include "portus/postgres_transaction.hpp"
#include "portus/util.hpp"
#include "sprint_projection.hpp"

namespace actio::team {
namespace {
using portus::Json;

bool closed(const Json& task) { return task.at("status") == "done" || task.at("status") == "cancelled"; }

template<class Match>
std::size_t count(const std::vector<const Json*>& tasks, Match match) {
    return static_cast<std::size_t>(std::ranges::count_if(tasks, [&](const Json* task) { return match(*task); }));
}

Json byStatus(const std::vector<const Json*>& tasks) {
    auto counts = Json::object();
    for (const auto* task : tasks) {
        const auto& status = task->at("status").as_string();
        counts.set(status, counts.at(status).as_number() + 1);
    }
    return counts;
}

// The sprint's fields the front desk needs, in Node's order.
Json pick(const Json& sprint, std::initializer_list<const char*> keys) {
    auto picked = Json::object();
    for (const auto* key : keys) picked.set(key, sprint.at(key));
    return picked;
}

Json activeSprint(const Json& sprint, const Json& tasks, const Json& project, std::int64_t nowMs) {
    std::vector<const Json*> inside, ofProject;
    double estimated = 0, done = 0;
    for (const auto& task : tasks.items()) {
        if (task.at("sprintId") != sprint.at("id")) continue;
        inside.push_back(&task);
        if (task.at("projectId") == project) ofProject.push_back(&task);
        const auto minutes = task.at("estimatedMinutes").as_number();
        if (task.at("status") == "done") done += minutes;
        if (task.at("status") != "cancelled") estimated += minutes;
    }
    const auto ai = count(inside, [](const Json& task) { return task.at("executorType") == "ai"; });
    auto summary = pick(sprint, {"id", "name", "goal", "status", "startsOn", "endsOn", "originalEndsOn", "bufferEndsOn",
                                 "cadenceDays", "capacityMinutes", "revision"});
    summary.set("tasks", Json::object({
        {"total", inside.size()},
        {"byStatus", byStatus(inside)},
        {"project", Json::object({{"total", ofProject.size()}, {"byStatus", byStatus(ofProject)}})},
        {"criticalPath", count(inside, [](const Json& task) { return !closed(task) && task.at("isCriticalPath").as_bool(); })},
        {"byExecutor", Json::object({{"human", inside.size() - ai}, {"ai", ai}})},
        {"overdue", count(inside, [&](const Json& task) {
            const auto& due = task.at("deadline");
            return !closed(task) && due.is_number() && due.as_number() * 1000 < static_cast<double>(nowMs);
        })},
        {"estimatedMinutes", estimated},
        {"doneMinutes", done},
    }));
    return summary;
}

Json teamSummary(const ProjectTeamPlan& team, const Json& project, std::int64_t nowMs) {
    Json active;
    std::vector<const Json*> planning, unassigned;
    for (const auto& sprint : team.sprints.items()) {
        if (active.is_null() && sprint.at("status") == "active") active = activeSprint(sprint, team.tasks, project, nowMs);
        if (sprint.at("status") == "planning") planning.push_back(&sprint);
    }
    std::ranges::stable_sort(planning, {}, [](const Json* sprint) {
        return std::pair(sprint->at("startsOn").as_string(), sprint->at("id").as_string());
    });
    auto upcoming = Json::array();
    for (const auto* sprint : planning) upcoming.push_back(pick(*sprint, {"id", "name", "goal", "startsOn", "endsOn"}));
    for (const auto& task : team.tasks.items()) {
        if (task.at("sprintId").is_null() && !closed(task)) unassigned.push_back(&task);
    }
    return Json::object({
        {"teamId", team.teamId}, {"teamName", team.teamName}, {"activeSprint", std::move(active)},
        {"planningSprints", std::move(upcoming)},
        {"backlogUnassigned", Json::object({{"total", unassigned.size()},
            {"project", count(unassigned, [&](const Json& task) { return task.at("projectId") == project; })}})},
    });
}
}

Json summarizeProjectSprints(std::string_view project, const std::vector<ProjectTeamPlan>& teams, std::int64_t nowMs) {
    const Json code(project);
    auto summaries = Json::array();
    for (const auto& team : teams) summaries.push_back(teamSummary(team, code, nowMs));
    return Json::object({{"project", project}, {"generatedAt", portus::iso_time(nowMs)}, {"teams", std::move(summaries)}});
}

Json readProjectSprints(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view code,
                        std::int64_t nowMs) {
    std::optional<std::vector<ProjectTeamPlan>> teams;
    portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        connection.query({"SET TRANSACTION ISOLATION LEVEL REPEATABLE READ, READ ONLY", {}, 0}, deadline);
        const auto rows = connection.query({"SELECT team_ids::text FROM project_refs WHERE code = $1 AND removed_at IS NULL",
                                            {code}, 1}, deadline);
        if (rows.empty()) return;
        teams.emplace();
        const auto ids = Json::parse(rows.front().at(0).value_or("[]"));
        const auto sql = "SELECT " + std::string(sprintDocument) + " FROM sprints WHERE team_id = $1 ORDER BY starts_on, id";
        for (const auto& id : ids.items()) {
            const auto& team = id.as_string();
            const auto names = connection.query({"SELECT name FROM team_refs WHERE id = $1", {team}, 1}, deadline);
            teams->push_back({team, names.empty() ? Json() : Json(names.front().at(0).value()),
                              queryJsonRows(connection, deadline, sql, {team}), listBacklogRows(connection, deadline, team)});
        }
    });
    return teams ? summarizeProjectSprints(code, *teams, nowMs) : Json();
}
}
