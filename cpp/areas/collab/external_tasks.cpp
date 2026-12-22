#include "external_tasks.hpp"
#include <cmath>
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "support.hpp"
#include "task_projection.hpp"
#include "task_write_lock.hpp"
#include "write_input.hpp"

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

// Node's `new Date(value)`: ISO 8601 text or epoch milliseconds, as UTC text for the timestamp column.
std::string parseDeadline(Session db, const Json& value) {
    if (value.is_number()) {
        const auto at = std::trunc(value.as_number());
        if (at < 0 || at > 253402300799999.0) throw WriteError("Invalid deadline");
        return portus::iso_time(static_cast<std::int64_t>(at));
    }
    if (!validString(value) || value.as_string().size() > 128) throw WriteError("Invalid deadline");
    const auto rows = db.query(R"sql(
        SELECT CASE WHEN $1 ~ '^[0-9]{4}-[0-9]{2}-[0-9]{2}([Tt ][0-9].*)?$' AND pg_input_is_valid($1, 'timestamptz')
            THEN to_char($1::timestamptz AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"') END)sql",
        {value.as_string()});
    if (rows.empty() || !rows.front().at(0)) throw WriteError("Invalid deadline");
    return *rows.front().at(0);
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
    if (truthy(input.at("deadline"))) due = parseDeadline(db, input.at("deadline"));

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

ProjectTaskChange updateProjectTask(Session db, std::string_view id, const std::function<const Json&()>& body) {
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
}
}
