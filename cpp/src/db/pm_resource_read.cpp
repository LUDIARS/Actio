// Domain: project-management
#include "pm_resource_read.hpp"
#include "all_rows.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:6fc810f0 */
#include "../../contracts/pm_tasks.hpp" /* augur-inject:contract-predicate:78249315 */
#include "../../contracts/pm_conflicts.hpp" /* augur-inject:contract-predicate:bafd3d46 */

namespace actio {
namespace {
using portus::Json;
constexpr std::string_view taskProjection = R"sql(
    SELECT json_build_object(
        'id', id, 'projectId', project_id, 'externalId', external_id, 'externalUrl', external_url,
        'title', title, 'description', description, 'status', status, 'priority', priority,
        'assignees', assignees, 'labels', labels, 'dueDate', due_date,
        'milestoneExternalId', milestone_external_id, 'milestoneName', milestone_name,
        'estimatedHours', estimated_hours, 'blockedBy', blocked_by, 'descriptionHash', description_hash,
        'dirtyFlag', dirty_flag, 'localUpdatedAt', local_updated_at, 'externalUpdatedAt', external_updated_at,
        'lastSyncedAt', last_synced_at,
        'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
        'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')
    ) FROM pm_tasks
    )sql";

Json list(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id,
          std::string_view sql, std::string_view key) {
    auto items = Json::array();
    if (!id.empty() && !id.contains('\0')) {
        for (const auto& row : readAllRows(connection, deadline, sql, {id}))
            items.push_back(Json::parse(row.at(0).value()));
    }
    return Json::object({{std::string(key), std::move(items)}});
}

Json read(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id,
          std::string_view sql) {
    if (id.empty() || id.contains('\0')) return {};
    const auto rows = connection.query({sql, {id}, 1}, deadline);
    return rows.empty() ? Json{} : Json::parse(rows.front().at(0).value());
}
}

Json listPmTasks(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project) { return ::augur::invoke_observed(::augur::ContractSpec{"C-68", "cf3bd2be", "src/db/pm_resource_read.cpp:40"}, actio::contracts::pm_tasks, [&]() -> Json { /* augur-inject:contract-wrap:cf3bd2be */
    return list(connection, deadline, project, std::string(taskProjection) + " WHERE project_id = $1", "tasks");
}, connection, deadline, project); /* augur-inject:contract-end:cf3bd2be */ }

Json readPmTask(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view task) {
    return read(connection, deadline, task, std::string(taskProjection) + " WHERE id = $1");
}

Json readPmTaskHistory(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view task) {
    return list(connection, deadline, task, R"sql(
        SELECT json_build_object('id', id, 'taskId', task_id, 'changeType', change_type,
            'changedFields', changed_fields, 'snapshotData', snapshot_data, 'detectedAt', detected_at)
        FROM pm_task_snapshots WHERE task_id = $1 ORDER BY detected_at DESC
        )sql", "history");
}

Json readPmTaskValidation(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view task) {
    return read(connection, deadline, task, R"sql(
        SELECT json_build_object('id', id, 'taskId', task_id, 'score', score, 'issues', issues,
            'suggestions', suggestions, 'relatedCommits', related_commits, 'testFiles', test_files,
            'validatedAt', validated_at)
        FROM pm_task_validations WHERE task_id = $1 ORDER BY validated_at DESC LIMIT 1
        )sql");
}

Json listPmConflicts(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project) { return ::augur::invoke_observed(::augur::ContractSpec{"C-69", "1df5a160", "src/db/pm_resource_read.cpp:65"}, actio::contracts::pm_conflicts, [&]() -> Json { /* augur-inject:contract-wrap:1df5a160 */
    return list(connection, deadline, project, R"sql(
        SELECT json_build_object('id', id, 'taskId', task_id, 'projectId', project_id, 'localVersion', local_version,
            'externalVersion', external_version, 'baseVersion', base_version, 'resolution', resolution,
            'resolvedData', resolved_data, 'status', status, 'createdAt', created_at_text, 'resolvedAt', resolved_at)
        FROM pm_conflicts WHERE project_id = $1 AND status = 'pending'
        )sql", "conflicts");
}, connection, deadline, project); /* augur-inject:contract-end:1df5a160 */ }
}
