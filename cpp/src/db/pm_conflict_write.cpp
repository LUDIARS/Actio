// Domain: project-management
#include "pm_conflict_write.hpp"
#include "pm_tracked_task.hpp"
#include "portus/id.hpp"
#include "write_input.hpp"
#include "portus/postgres_transaction.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:a51beb32 */
#include "../../contracts/pm_conflict_resolved.hpp" /* augur-inject:contract-predicate:599ce3b6 */

namespace actio {
namespace {
using portus::Json;

void applyResolution(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id,
                     std::string_view resolution, const portus::DbRow& conflict, const Json& merged,
                     const Json& external, bool dirty) {
    const auto& task = conflict.at(0).value();
    const auto& project = conflict.at(1).value();
    const auto payload = merged.dump();
    const auto hash = pmDescriptionHash(merged.at("description"));
    const auto times = connection.query({R"sql(
        UPDATE pm_conflicts SET resolution = $2, resolved_data = $3::jsonb, status = 'resolved',
            resolved_at = to_char(CURRENT_TIMESTAMP AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')
        WHERE id = $1 RETURNING resolved_at
        )sql", {id, resolution, payload}, 1}, deadline);
    const auto& now = times.at(0).at(0).value();
    connection.query({R"sql(
        UPDATE pm_tasks SET title = p->>'title', description = p->>'description', status = p->>'status',
            priority = p->>'priority', assignees = p->'assignees', labels = p->'labels',
            due_date = p->>'dueDate', milestone_external_id = p->>'milestoneExternalId',
            milestone_name = p->>'milestoneName', description_hash = $3, dirty_flag = $4::integer,
            local_updated_at = $5, updated_at = CURRENT_TIMESTAMP AT TIME ZONE 'UTC'
        FROM (SELECT $2::jsonb AS p) AS patch WHERE id = $1
        )sql", {task, payload, hash, dirty ? "1" : "0", now}, 0}, deadline);
    connection.query({R"sql(
        INSERT INTO pm_task_snapshots (id, task_id, change_type, changed_fields, snapshot_data, detected_at)
        VALUES ($1, $2, 'resolved', '{}'::jsonb, $3::jsonb, $4)
        )sql", {portus::uuidv4(), task, external.dump(), now}, 0}, deadline);
    connection.query({"DELETE FROM pm_analytics_cache WHERE project_id = $1", {project}, 0}, deadline);
}
}

Json resolvePmConflict(portus::DbConnection& connection, portus::DbDeadline deadline,
                       std::string_view id, const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-72", "00753acd", "src/db/pm_conflict_write.cpp:41"}, actio::contracts::pm_conflict_resolved, [&]() -> Json { /* augur-inject:contract-wrap:00753acd */
    const auto& resolution = input.at("resolution").as_string();
    const auto* patch = input.find("resolvedData");
    if ((resolution != "force_external" && resolution != "keep_local" && resolution != "manual")
        || (patch && !patch->is_object())) throw WriteError("Invalid request");
    if (resolution == "manual" && !patch) throw WriteError("manual では resolvedData が必要です");
    if (id.empty() || id.contains('\0')) throw WriteError("Conflict not found", 404);
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        const auto rows = connection.query({R"sql(
            SELECT task_id, project_id, status, base_version, local_version, external_version
            FROM pm_conflicts WHERE id = $1 FOR UPDATE
            )sql", {id}, 1}, deadline);
        if (rows.empty()) throw WriteError("Conflict not found", 404);
        const auto& conflict = rows.front();
        if (conflict.at(2) != "pending") throw WriteError("このコンフリクトは解決済みです", 409);
        const auto external = pmTrackedTask(Json::parse(conflict.at(5).value()));
        auto merged = external;
        if (resolution != "force_external") {
            const auto local = pmTrackedTask(Json::parse(conflict.at(4).value()));
            merged = resolution == "keep_local" ? local
                : mergePmTrackedTask(pmTrackedTask(Json::parse(conflict.at(3).value())), local, external, *patch);
        }
        const bool dirty = pmTrackedTaskDiffers(external, merged);
        applyResolution(connection, deadline, id, resolution, conflict, merged, external, dirty);
        return Json::object({{"message", "Conflict resolved"}, {"conflictId", id},
                             {"resolution", resolution}, {"resolvedData", std::move(merged)}, {"dirty", dirty}});
    });
}, connection, deadline, id, input); /* augur-inject:contract-end:00753acd */ }

bool applyPmConflict(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id,
                     std::string_view resolution, const Json& merged, const Json& external) {
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        const auto rows = connection.query({
            "SELECT task_id, project_id FROM pm_conflicts WHERE id = $1 AND status = 'pending' FOR UPDATE",
            {id}, 1}, deadline);
        if (rows.empty()) return false;
        applyResolution(connection, deadline, id, resolution, rows.front(), merged, external,
                        pmTrackedTaskDiffers(external, merged));
        return true;
    });
}
}
