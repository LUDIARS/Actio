// Domain: project-management
#include "project.hpp"
#include "database.hpp"
#include "all_rows.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio::pm {
namespace {
using portus::Json;
constexpr std::string_view projectColumns = R"sql(
    SELECT id, name, source, source_config, sync_interval_minutes, last_synced_at, last_sync_result,
        reminder_settings, owner_id FROM pm_projects
    )sql";

Project projectFrom(const portus::DbRow& row) {
    const auto json = [&](std::size_t column) { return row.at(column) ? Json::parse(*row.at(column)) : Json(); };
    return {row.at(0).value(), row.at(1).value(), row.at(2).value(), json(3), json(4).as_number(),
            row.at(5) ? Json(*row.at(5)) : Json(), json(6), json(7), row.at(8).value()};
}
}

std::optional<Project> findProject(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id) {
    if (id.empty() || id.contains('\0')) return std::nullopt;
    const auto rows = connection.query({std::string(projectColumns) + " WHERE id = $1", {id}, 1}, deadline);
    return rows.empty() ? std::nullopt : std::optional(projectFrom(rows.front()));
}

std::vector<Project> listProjects(portus::DbConnection& connection, portus::DbDeadline deadline) {
    std::vector<Project> projects;
    for (const auto& row : readAllRows(connection, deadline, projectColumns, {})) projects.push_back(projectFrom(row));
    return projects;
}

void deleteProject(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id) {
    portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        for (const std::string_view sql : {
                "DELETE FROM pm_task_snapshots WHERE task_id IN (SELECT id FROM pm_tasks WHERE project_id = $1)",
                "DELETE FROM pm_task_validations WHERE task_id IN (SELECT id FROM pm_tasks WHERE project_id = $1)",
                "DELETE FROM pm_conflicts WHERE project_id = $1",
                "DELETE FROM pm_tasks WHERE project_id = $1",
                "DELETE FROM pm_milestones WHERE project_id = $1",
                "DELETE FROM pm_analytics_cache WHERE project_id = $1",
                "DELETE FROM pm_projects WHERE id = $1"})
            connection.query({sql, {id}, 0}, deadline);
    });
}

std::vector<Json> listTasks(portus::DbConnection& connection, portus::DbDeadline deadline,
                            std::string_view project, bool onlyDirty) {
    if (project.empty() || project.contains('\0')) return {};
    const auto sql = std::string(R"sql(
        SELECT json_build_object(
            'id', id, 'projectId', project_id, 'externalId', external_id, 'externalUrl', external_url,
            'title', title, 'description', description, 'status', status, 'priority', priority,
            'assignees', assignees, 'labels', labels, 'dueDate', due_date,
            'milestoneExternalId', milestone_external_id, 'milestoneName', milestone_name,
            'estimatedHours', estimated_hours, 'blockedBy', blocked_by, 'dirtyFlag', dirty_flag)
        FROM pm_tasks WHERE project_id = $1
        )sql") + (onlyDirty ? " AND dirty_flag = 1" : "");
    std::vector<Json> tasks;
    for (const auto& row : readAllRows(connection, deadline, sql, {project})) tasks.push_back(Json::parse(row.at(0).value()));
    return tasks;
}

void updateTask(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id, const Json& patch) {
    const auto document = patch.dump();
    connection.query({R"sql(
        UPDATE pm_tasks SET
            title = CASE WHEN p ? 'title' THEN p->>'title' ELSE title END,
            description = CASE WHEN p ? 'description' THEN p->>'description' ELSE description END,
            status = CASE WHEN p ? 'status' THEN p->>'status' ELSE status END,
            priority = CASE WHEN p ? 'priority' THEN p->>'priority' ELSE priority END,
            assignees = CASE WHEN p ? 'assignees' THEN p->'assignees' ELSE assignees END,
            labels = CASE WHEN p ? 'labels' THEN p->'labels' ELSE labels END,
            due_date = CASE WHEN p ? 'dueDate' THEN p->>'dueDate' ELSE due_date END,
            milestone_external_id = CASE WHEN p ? 'milestoneExternalId' THEN p->>'milestoneExternalId' ELSE milestone_external_id END,
            milestone_name = CASE WHEN p ? 'milestoneName' THEN p->>'milestoneName' ELSE milestone_name END,
            estimated_hours = CASE WHEN p ? 'estimatedHours' THEN (p->>'estimatedHours')::double precision ELSE estimated_hours END,
            blocked_by = CASE WHEN p ? 'blockedBy' THEN p->'blockedBy' ELSE blocked_by END,
            description_hash = CASE WHEN p ? 'descriptionHash' THEN p->>'descriptionHash' ELSE description_hash END,
            dirty_flag = CASE WHEN p ? 'dirtyFlag' THEN (p->>'dirtyFlag')::integer ELSE dirty_flag END,
            local_updated_at = CASE WHEN p ? 'localUpdatedAt' THEN p->>'localUpdatedAt' ELSE local_updated_at END,
            external_updated_at = CASE WHEN p ? 'externalUpdatedAt' THEN p->>'externalUpdatedAt' ELSE external_updated_at END,
            last_synced_at = CASE WHEN p ? 'lastSyncedAt' THEN p->>'lastSyncedAt' ELSE last_synced_at END,
            updated_at = CURRENT_TIMESTAMP AT TIME ZONE 'UTC'
        FROM (SELECT $2::jsonb AS p) AS patch WHERE id = $1
        )sql", {id, document}, 0}, deadline);
}

void invalidateAnalytics(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project) {
    connection.query({"DELETE FROM pm_analytics_cache WHERE project_id = $1", {project}, 0}, deadline);
}
}
