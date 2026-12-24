// Domain: planning-support
#include "store.hpp"
#include <set>
#include "backlog_rows.hpp"
#include "json_query.hpp"
#include "engine.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "sprint_projection.hpp"
#include "write_input.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;
constexpr portus::JsonParseLimits stored{.max_depth = 512};

constexpr std::string_view savedDocument = "json_build_object('revision', revision, 'input', input_json, 'updatedAt', updated_at)";
Json saved(const portus::DbRow& row) {
    auto plan = Json::parse(row.at(0).value());
    plan.set("input", engine::parseInput(Json::parse(plan.at("input").as_string(), stored)));
    return plan;
}

constexpr std::string_view runDocument = R"sql(json_build_object('id', id, 'teamId', team_id, 'projectId', project_id,
    'state', state, 'runId', run_id, 'createdAt', created_at, 'taskIds', task_ids))sql";
Json execution(const portus::DbRow& row) {
    static const auto ids = shape::array(shape::text());
    auto record = Json::parse(row.at(0).value());
    record.set("taskIds", shape::parse(ids, Json::parse(record.at("taskIds").as_string())));
    return record;
}

void refuseAutonomousTasks(const Sql& sql, const std::string& team, const Json& taskIds) {
    const auto loop = sql.row("SELECT sprint_id FROM autonomous_sprint_runs WHERE team_id = $1", {team});
    if (!loop) return;
    std::set<std::string> outgoing;
    for (const auto& id : taskIds.items()) outgoing.insert(id.as_string());
    const auto owned = sql.documents("SELECT to_json(id) FROM tasks WHERE team_id = $1 AND sprint_id = $2 ORDER BY id FOR UPDATE",
        {team, loop->at(0)});
    for (const auto& id : owned.items())
        if (outgoing.contains(id.as_string())) throw WriteError("自律スプリントのタスクは dots が管制します", 409);
}
}

TeamPlan readTeamPlan(portus::DbConnection& connection, portus::DbDeadline deadline, const std::string& team) {
    return {listBacklogRows(connection, deadline, team), queryJsonRows(connection, deadline,
        "SELECT " + std::string(sprintDocument) + " FROM sprints WHERE team_id = $1 ORDER BY starts_on, id", {team})};
}

Json loadGuidance(const Sql& sql, const std::string& team, const Json& project, const Json& sprint) {
    const auto row = sql.row("SELECT " + std::string(savedDocument) + " FROM terpsichore_plans WHERE team_id = $1 AND scope_key = $2",
        {team, Json::array({project, sprint}).dump()});
    return row ? saved(*row) : Json();
}

Json saveGuidance(const Sql& sql, const std::string& team, const std::string& actor, const Json& input, const Json& revision,
                  std::int64_t now) {
    const auto key = Json::array({input.at("projectId"), input.at("sprintId")}).dump();
    const auto returned = " RETURNING " + std::string(savedDocument);
    const auto row = revision == Json(0)
        ? sql.row(R"sql(INSERT INTO terpsichore_plans(team_id, scope_key, input_json, revision, actor_id, updated_at)
            VALUES ($1, $2, $3, 1, $4, $5) ON CONFLICT(team_id, scope_key) DO NOTHING)sql" + returned,
            {team, key, input.dump(), actor, portus::iso_time(now)})
        : sql.row(R"sql(UPDATE terpsichore_plans SET input_json = $3, revision = revision + 1, actor_id = $4, updated_at = $5
            WHERE team_id = $1 AND scope_key = $2 AND revision = $6)sql" + returned,
            {team, key, input.dump(), actor, portus::iso_time(now), revision.dump()});
    if (!row) throw WriteError("支援計画が他で更新されています。再読み込みして内容を確認してください", 409);
    return saved(*row);
}

Json autonomousSprint(const Sql& sql, const std::string& team) {
    return sql.plan(team, false, [&](const Sql& locked) {
        const auto loop = locked.row("SELECT sprint_id FROM autonomous_sprint_runs WHERE team_id = $1", {team});
        return loop ? Json(loop->at(0).value()) : Json();
    });
}

Json latestExecution(const Sql& sql, const std::string& team, const std::string& project) {
    const auto row = sql.row("SELECT " + std::string(runDocument) + R"sql( FROM terpsichore_runs WHERE team_id = $1 AND project_id = $2
        ORDER BY CASE WHEN state IN ('submitting', 'running', 'unknown') THEN 0 ELSE 1 END, created_at DESC, id DESC LIMIT 1)sql",
        {team, project});
    return row ? execution(*row) : Json();
}

Json reserveExecution(const Sql& sql, const std::string& team, const std::string& actor, const Json& manifest, std::int64_t now) {
    auto taskIds = Json::array();
    for (const auto& task : manifest.at("tasks").items()) taskIds.push_back(task.at("id"));
    const auto row = sql.plan(team, true, [&](const Sql& locked) {
        refuseAutonomousTasks(locked, team, taskIds);
        return locked.row(R"sql(INSERT INTO terpsichore_runs(id, team_id, project_id, actor_id, task_ids, manifest_json, state, created_at)
            VALUES ($1, $2, $3, $4, $5, $6, 'submitting', $7) ON CONFLICT DO NOTHING RETURNING )sql" + std::string(runDocument),
            {portus::uuidv4(), team, manifest.at("projectId").as_string(), actor, taskIds.dump(), manifest.dump(), portus::iso_time(now)});
    });
    if (!row) throw WriteError("このプロジェクトは実行中、または受付結果の確認待ちです。状態を確認してください", 409);
    return execution(*row);
}

Json executionManifest(const Sql& sql, const std::string& team, const std::string& id) {
    const auto row = sql.row("SELECT manifest_json FROM terpsichore_runs WHERE id = $1 AND team_id = $2", {id, team});
    if (!row) throw WriteError("委託が見つかりません", 404);
    return engine::parseExecutionManifest(Json::parse(row->at(0).value(), stored));
}

void observeExecution(const Sql& sql, const std::string& id, const std::optional<std::string>& run, const std::string& state) {
    sql.run("UPDATE terpsichore_runs SET run_id = $1, state = $2 WHERE id = $3 AND state IN ('submitting', 'running', 'unknown')",
        {run, state, id});
}
}
