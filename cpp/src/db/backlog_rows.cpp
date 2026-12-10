#include "backlog_rows.hpp"
#include <algorithm>
#include <cmath>
#include "backlog_fingerprint.hpp"
#include "portus/env.hpp"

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
        'deadline', floor(extract(epoch FROM t.deadline)), 'estimatedMinutes', t.estimated_minutes,
        'sprintId', t.sprint_id, 'category', t.category, 'groupId', p.group_id,
        'position', COALESCE(p.position, 0), 'executorType', t.executor_type, 'aiExecutor', t.ai_executor,
        'isCriticalPath', t.is_critical_path, 'slackDays', t.slack_days, 'criticalPathError', t.critical_path_error,
        'blockedBy', t.blocked_by, 'durationDays', t.duration_days,
        'updatedAt', floor(extract(epoch FROM t.updated_at)))
    FROM tasks t LEFT JOIN backlog_placements p ON p.task_id = t.id
    WHERE t.team_id = $1 AND t.lane = 'backlog'
)sql";
constexpr std::string_view orderByBacklog = " ORDER BY COALESCE(p.position, 0), t.created_at, t.id";
// Each query returns one JSON field per row. Bound both the row count and potential bytes.
constexpr auto batchSize = std::min(portus::db_max_rows, portus::db_max_result_bytes / portus::db_max_value_bytes);

const std::chrono::time_zone* nodeTimeZone() {
    // postgres.js parses timestamp without time zone through JavaScript's local Date constructor.
    static const auto* zone = [] {
        if (const auto tz = portus::get_env("TZ"); !tz.empty()) {
            try { return std::chrono::locate_zone(tz); }
            catch (const std::runtime_error&) {
                // Node uses UTC for an unrecognized explicit TZ.
                return std::chrono::locate_zone("UTC");
            }
        }
        return std::chrono::current_zone();
    }();
    return zone;
}

Json parseNodeTimestamp(const Json& wallSeconds) {
    using namespace std::chrono;
    constexpr auto bound = 8'640'000'100'000.0;
    const auto seconds = wallSeconds.as_number();
    if (!wallSeconds.is_number() || !std::isfinite(seconds) || std::abs(seconds) > bound) return {};
    const auto local = local_seconds{std::chrono::seconds{static_cast<long long>(seconds)}};
    // Date chooses the earlier instant on overlap and advances across gaps.
    const auto offset = nodeTimeZone()->get_info(local).first.offset;
    const auto epoch = (local.time_since_epoch() - offset).count();
    return std::abs(epoch) <= 8'640'000'000'000LL ? Json(epoch) : Json();
}

Json backlogTask(Json row) {
    row.set("deadline", parseNodeTimestamp(row.at("deadline")));
    row.set("updatedAt", parseNodeTimestamp(row.at("updatedAt")));
    // PostgreSQL emits non-finite float8 values as JSON strings. Node's Number parser
    // preserves NaN and infinities, which JSON.stringify represents as null.
    if (row.at("slackDays").is_string()) row.set("slackDays", Json());
    row.set("fingerprint", backlogFingerprint(row));
    return row;
}

Json projected(Json document, Json (*project)(Json)) {
    if (!project) return document;
    return project(std::move(document));
}
}

Json readPlanningRows(DbConnection& connection, DbDeadline deadline, std::string_view team,
                      const std::string& pagedSql, Json (*project)(Json)) {
    auto rows = Json::array();
    const auto limit = std::to_string(batchSize);
    std::size_t offset = 0;
    while (true) {
        const auto from = std::to_string(offset);
        const auto page = connection.query({pagedSql, {team, limit, from}, batchSize}, deadline);
        for (const auto& row : page)
            rows.push_back(projected(Json::parse(row.at(0).value()), project));
        if (page.size() < batchSize) return rows;
        offset += page.size();
    }
}

Json listBacklogRows(DbConnection& connection, DbDeadline deadline, std::string_view team) {
    const auto sql = std::string(backlogRows) + std::string(orderByBacklog) + " LIMIT $2 OFFSET $3";
    return readPlanningRows(connection, deadline, team, sql, backlogTask);
}

Json lockBacklogRows(DbConnection& connection, DbDeadline deadline, std::string_view team, const Json& ids) {
    const auto sql = std::string(backlogRows) +
        " AND t.id IN (SELECT jsonb_array_elements_text($2::jsonb)) ORDER BY t.id FOR UPDATE OF t";
    auto tasks = Json::array();
    const auto& items = ids.items();
    for (std::size_t start = 0; start < items.size(); start += batchSize) {
        const auto size = std::min(batchSize, items.size() - start);
        auto selection = Json::array();
        for (std::size_t offset = 0; offset < size; ++offset) selection.push_back(items[start + offset]);
        const auto selected = selection.dump();
        const auto rows = connection.query({sql, {team, selected}, size}, deadline);
        for (const auto& row : rows) tasks.push_back(backlogTask(Json::parse(row.at(0).value())));
    }
    return tasks;
}
}
