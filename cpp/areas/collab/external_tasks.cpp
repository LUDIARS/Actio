// Domain: external-modules
#include "external_tasks.hpp"
#include "js_date.hpp"
#include "portus/id.hpp"
#include "support.hpp"
#include "task_projection.hpp"
#include "task_write_lock.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:c5b3d178 */
#include "contracts/update_project_task_contract.hpp" /* augur-inject:contract-predicate:d81bfbed */

namespace actio::collab {
namespace {
using portus::Json;

[[noreturn]] void missingTask() { throw WriteError("Task not found", 404); }

bool validPriority(const Json& value) {
    return value == Json("low") || value == Json("medium") || value == Json("high") || value == Json("critical");
}

[[noreturn]] void refusePriority() { throw WriteError("priority must be one of low, medium, high, critical"); }

// Node's normalizeStatus: Memoria's todo and doing are accepted as aliases.
std::string normalizeStatus(const Json& requested) {
    const auto& status = requested.as_string();
    if (status == "todo") return "open";
    if (status == "doing") return "in_progress";
    for (const auto* valid : {"open", "in_progress", "blocked", "done", "cancelled"}) {
        if (status == valid) return status;
    }
    throw WriteError("status must be one of open, in_progress, blocked, done, cancelled");
}

// The deadline as UTC text for the timestamp column.
std::string parseDeadline(const Json& value) {
    const auto at = jsDate(value);
    if (!at) throw WriteError("Invalid deadline");
    return jsIsoString(*at);
}
}

Json listProjectTasks(Session db, std::string_view project) {
    return readList(db, {taskDocument(TaskProjection::full), "tasks WHERE project_id = $1", "created_at", "id",
                         {std::string(project)}, true});
}

Json readProjectTask(Session db, std::string_view id) {
    auto task = oneDocument(db.query("SELECT " + taskDocument(TaskProjection::full)
        + " FROM tasks WHERE id = $1 AND project_id <> ''", {id}));
    if (task.is_null()) missingTask();
    return task;
}

Json createProjectTask(Session db, const Json& input) {
    const auto* projectKey = input.at("projectId").is_null() ? "project_id" : "projectId";
    if (!truthy(input.at(projectKey))) throw WriteError("projectId is required");
    if (!truthy(input.at("title"))) throw WriteError("title is required");
    if (!truthy(input.at("ownerId"))) throw WriteError("ownerId is required");
    const auto& priority = input.at("priority");
    if (truthy(priority) && !validPriority(priority)) refusePriority();
    std::optional<std::string> due;
    if (truthy(input.at("deadline"))) due = parseDeadline(input.at("deadline"));

    // Node keeps an empty priority: only null and missing fall back to medium.
    const std::vector<std::optional<std::string>> values{
        portus::uuidv4(), textField(input, "ownerId"), textField(input, projectKey), textField(input, "title"),
        textField(input, "description"), textField(input, "priority").value_or("medium"), due,
        integerField(input, "estimatedMinutes")};
    const std::string now(sql_now);
    const auto sql = "INSERT INTO tasks(id, owner_id, project_id, title, description, priority, deadline, "
        "estimated_minutes, status, kind, creator_type, created_at, updated_at) "
        "VALUES ($1, $2, $3, $4, $5, $6, $7::timestamp, $8::integer, 'open', 'task', 'human', " + now + ", " + now + ") "
        "RETURNING " + taskDocument(TaskProjection::full);
    return oneDocument(db.query(sql, bindAll(values)));
}

ProjectTaskChange updateProjectTask(Session db, std::string_view id, const std::function<const Json&()>& body) { return ::augur::invoke_observed(::augur::ContractSpec{"C-144", "3af00e2d", "areas/collab/external_tasks.cpp:76"}, actio::contracts::update_project_task, [&]() -> ProjectTaskChange { /* augur-inject:contract-wrap:3af00e2d */
    lockTaskWrites(db.connection, db.deadline);
    auto before = oneDocument(db.query("SELECT " + taskDocument(TaskProjection::full)
        + " FROM tasks WHERE id = $1 AND project_id <> '' FOR UPDATE", {id}));
    if (before.is_null()) missingTask();

    const auto& input = body();
    const auto* status = input.find("status");
    const auto* priority = input.find("priority");
    const auto* estimate = input.find("estimatedMinutes");
    std::optional<std::string> nextStatus;
    if (status) nextStatus = normalizeStatus(*status);
    if (priority && !validPriority(*priority)) refusePriority();
    if (!status && !priority && !estimate)
        throw WriteError("at least one of status, priority, estimatedMinutes is required");

    const std::vector<std::optional<std::string>> values{
        std::string(id), nextStatus, priority ? textField(input, "priority") : std::nullopt,
        estimate ? "true" : "false", integerField(input, "estimatedMinutes")};
    const std::string now(sql_now);
    // Finishing keeps the first completion time, and any other status clears it.
    const auto sql = "UPDATE tasks SET status = COALESCE($2, status), priority = COALESCE($3, priority), "
        "estimated_minutes = CASE WHEN $4::boolean THEN $5::integer ELSE estimated_minutes END, "
        "completed_at = CASE WHEN $2 IS NULL THEN completed_at WHEN $2 = 'done' THEN COALESCE(completed_at, " + now + ") END, "
        "updated_at = " + now + " WHERE id = $1 RETURNING " + taskDocument(TaskProjection::full);
    return {std::move(before), oneDocument(db.query(sql, bindAll(values)))};
}, db, id, body); /* augur-inject:contract-end:3af00e2d */ }
}
