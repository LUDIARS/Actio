// Domain: sprint-human-gates
#include "backlog_rows.hpp"
#include "all_rows.hpp"
#include "backlog_fingerprint.hpp"
#include "db_time.hpp"

namespace actio {
namespace {
using portus::Json;
using portus::DbConnection;
using portus::DbDeadline;

// PostgreSQL json (not jsonb) preserves the exact order of the Node SELECT columns.
constexpr std::string_view backlogRows = R"sql(
    SELECT json_build_object(
        'id', t.id, 'title', t.title, 'description', t.description, 'requirements', t.requirements,
        'status', t.status, 'priority', t.priority, 'assigneeId', t.assignee_id, 'projectId', t.project_id,
        'deadline', t.deadline::text, 'estimatedMinutes', t.estimated_minutes,
        'sprintId', t.sprint_id, 'category', t.category, 'groupId', p.group_id,
        'position', COALESCE(p.position, 0), 'executorType', t.executor_type, 'aiExecutor', t.ai_executor,
        'isCriticalPath', t.is_critical_path, 'slackDays', t.slack_days, 'criticalPathError', t.critical_path_error,
        'blockedBy', t.blocked_by, 'durationDays', t.duration_days,
        'updatedAt', t.updated_at::text)
    FROM tasks t LEFT JOIN backlog_placements p ON p.task_id = t.id
    WHERE t.team_id = $1 AND t.lane = 'backlog'
)sql";

Json backlogTask(Json row) {
    // PostgreSQL emits non-finite float8 values as JSON strings. Node's Number parser
    // preserves NaN and infinities, which JSON.stringify represents as null.
    if (row.at("slackDays").is_string()) row.set("slackDays", Json());
    // Node hashes the row as read, with PostgreSQL's timestamp text, and converts the times afterwards.
    const auto fingerprint = backlogFingerprint(row);
    row.set("deadline", epochSeconds(row.at("deadline")));
    row.set("updatedAt", epochSeconds(row.at("updatedAt")));
    row.set("fingerprint", fingerprint);
    return row;
}

Json backlogTasks(const std::vector<portus::DbRow>& rows) {
    auto tasks = Json::array();
    for (const auto& row : rows) tasks.push_back(backlogTask(Json::parse(row.at(0).value())));
    return tasks;
}
}

Json listBacklogRows(DbConnection& connection, DbDeadline deadline, std::string_view team) {
    return backlogTasks(readAllRows(connection, deadline,
        std::string(backlogRows) + " ORDER BY COALESCE(p.position, 0), t.created_at, t.id", {team}));
}

Json lockBacklogRows(DbConnection& connection, DbDeadline deadline, std::string_view team, const Json& ids) {
    const auto selected = ids.dump();
    return backlogTasks(readAllRows(connection, deadline, std::string(backlogRows)
        + " AND t.id IN (SELECT jsonb_array_elements_text($2::jsonb)) ORDER BY t.id FOR UPDATE OF t", {team, selected}));
}
}
