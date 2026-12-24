// Domain: project-management
#include "sync_store.hpp"
#include "all_rows.hpp"
#include "portus/id.hpp"

namespace actio::pm {
using portus::Json;

std::vector<Json> PostgresSyncStore::tasks(const std::string& project) {
    return listTasks(database_.connection(), Database::deadline(), project);
}

std::vector<Json> PostgresSyncStore::dirtyTasks(const std::string& project) {
    return listTasks(database_.connection(), Database::deadline(), project, true);
}

std::map<std::string, Json, std::less<>> PostgresSyncStore::latestSnapshots(const std::string& project, bool onlyDirty) {
    // Of two snapshots in the same millisecond Node keeps the one it reads first, hence ctid.
    const auto sql = std::string(R"sql(
        SELECT DISTINCT ON (s.task_id) s.task_id, s.snapshot_data
        FROM pm_task_snapshots s JOIN pm_tasks t ON t.id = s.task_id
        WHERE t.project_id = $1)sql") + (onlyDirty ? " AND t.dirty_flag = 1" : "")
        + R"sql( ORDER BY s.task_id, s.detected_at COLLATE "C" DESC, s.ctid)sql";
    std::map<std::string, Json, std::less<>> latest;
    for (const auto& row : readAllRows(database_.connection(), Database::deadline(), sql, {project}))
        latest.emplace(row.at(0).value(), Json::parse(row.at(1).value()));
    return latest;
}

std::vector<PendingConflict> PostgresSyncStore::pendingConflicts(const std::string& project) {
    std::vector<PendingConflict> conflicts;
    for (const auto& row : readAllRows(database_.connection(), Database::deadline(),
            "SELECT id, task_id, external_version FROM pm_conflicts WHERE project_id = $1 AND status = 'pending'", {project}))
        conflicts.push_back({row.at(0).value(), row.at(1).value(), Json::parse(row.at(2).value())});
    return conflicts;
}

void PostgresSyncStore::createTask(const Json& task) {
    const auto document = task.dump();
    database_.query(R"sql(
        INSERT INTO pm_tasks (id, project_id, external_id, external_url, title, description, status, priority,
            assignees, labels, due_date, milestone_external_id, milestone_name, blocked_by, description_hash,
            dirty_flag, external_updated_at, last_synced_at, created_at, updated_at)
        SELECT p->>'id', p->>'projectId', p->>'externalId', p->>'externalUrl', p->>'title', p->>'description',
            p->>'status', p->>'priority', p->'assignees', p->'labels', p->>'dueDate', p->>'milestoneExternalId',
            p->>'milestoneName', '[]'::jsonb, p->>'descriptionHash', 0, p->>'externalUpdatedAt', p->>'lastSyncedAt',
            CURRENT_TIMESTAMP AT TIME ZONE 'UTC', CURRENT_TIMESTAMP AT TIME ZONE 'UTC'
        FROM (SELECT $1::jsonb AS p) AS input
        )sql", {document}, 0);
}

void PostgresSyncStore::updateTask(const std::string& id, const Json& patch) {
    pm::updateTask(database_.connection(), Database::deadline(), id, patch);
}

void PostgresSyncStore::createSnapshot(const Json& snapshot) {
    const auto document = snapshot.dump();
    database_.query(R"sql(
        INSERT INTO pm_task_snapshots (id, task_id, change_type, changed_fields, snapshot_data, detected_at)
        SELECT p->>'id', p->>'taskId', p->>'changeType', p->'changedFields', p->'snapshotData', p->>'detectedAt'
        FROM (SELECT $1::jsonb AS p) AS input
        )sql", {document}, 0);
}

void PostgresSyncStore::createConflict(const Json& conflict) {
    const auto document = conflict.dump();
    database_.query(R"sql(
        INSERT INTO pm_conflicts (id, task_id, project_id, local_version, external_version, base_version, resolution,
            resolved_data, status, created_at_text, resolved_at)
        SELECT p->>'id', p->>'taskId', p->>'projectId', p->'localVersion', p->'externalVersion', p->'baseVersion',
            p->>'resolution', nullif(p->'resolvedData', 'null'::jsonb), p->>'status', p->>'createdAt', p->>'resolvedAt'
        FROM (SELECT $1::jsonb AS p) AS input
        )sql", {document}, 0);
}

void PostgresSyncStore::refreshConflict(const std::string& id, const Json& externalVersion) {
    const auto document = externalVersion.dump();
    database_.query("UPDATE pm_conflicts SET external_version = $2::jsonb WHERE id = $1", {id, document}, 0);
}

void PostgresSyncStore::saveResult(const std::string& project, const std::string* lastSyncedAt, const Json& result) {
    // The failure being recorded may have cost the old lease.
    database_.release();
    const auto document = result.dump();
    database_.query(R"sql(
        UPDATE pm_projects SET last_synced_at = coalesce($2, last_synced_at), last_sync_result = $3::jsonb,
            updated_at = CURRENT_TIMESTAMP AT TIME ZONE 'UTC' WHERE id = $1
        )sql", {project, lastSyncedAt ? portus::DbText(*lastSyncedAt) : std::nullopt, document}, 0);
}

void PostgresSyncStore::invalidateAnalytics(const std::string& project) {
    pm::invalidateAnalytics(database_.connection(), Database::deadline(), project);
}

void PostgresSyncStore::saveMilestones(const std::string& project, const std::vector<ExternalMilestone>& milestones) {
    if (milestones.empty()) return;
    const auto text = [](const Json& value) { return value.is_string() ? portus::DbText(value.as_string()) : std::nullopt; };
    database_.transaction([&] {
        for (const auto& milestone : milestones) {
            const auto id = portus::uuidv4();
            const auto updated = database_.query(R"sql(
                UPDATE pm_milestones SET title = $3, description = $4, due_date = $5, state = $6, external_updated_at = $7,
                    updated_at = CURRENT_TIMESTAMP AT TIME ZONE 'UTC'
                WHERE id = (SELECT id FROM pm_milestones WHERE project_id = $1 AND external_id = $2 LIMIT 1) RETURNING id
                )sql", {project, milestone.externalId, text(milestone.title), text(milestone.description),
                         text(milestone.dueDate), text(milestone.state), text(milestone.updatedAt)}, 1);
            if (!updated.empty()) continue;
            database_.query(R"sql(
                INSERT INTO pm_milestones (id, project_id, external_id, title, description, due_date, state,
                    external_updated_at, created_at, updated_at)
                VALUES ($8, $1, $2, $3, $4, $5, $6, $7,
                    CURRENT_TIMESTAMP AT TIME ZONE 'UTC', CURRENT_TIMESTAMP AT TIME ZONE 'UTC')
                )sql", {project, milestone.externalId, text(milestone.title), text(milestone.description),
                         text(milestone.dueDate), text(milestone.state), text(milestone.updatedAt), id}, 0);
        }
    });
}
}
