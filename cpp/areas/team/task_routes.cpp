#include "routes.hpp"
#include "task_read.hpp"
#include "task_write.hpp"

namespace actio::team {
namespace {
using portus::Json;

// Node answers 404 and 403 before it reads the body.
void requireEditableTask(HttpCall& call, const std::string& id) {
    const auto task = id.empty() ? Json() : readTaskDetail(call.db(), call.deadline, id);
    if (task.is_null()) throw HttpReject(404, "Task not found");
    if (task.at("ownerId") != Json(call.principal.id) && task.at("assigneeId") != Json(call.principal.id))
        throw HttpReject(403, "Forbidden");
}

// Node serves PUT and PATCH with one handler. Like the migrated PATCH, this one still acts for the local owner only.
portus::Reply putTask(HttpCall& call) {
    if (!call.principal.localOwner()) throw HttpReject(401, "Authentication required");
    const auto id = call.param("id");
    try {
        call.body();
    } catch (const std::exception&) {
        requireEditableTask(call, id);
        throw;
    }
    if (id.empty()) throw HttpReject(404, "Task not found");
    return privateJson(Json::object({{"task", patchTask(call.db(), call.deadline, id, call.body())}}));
}

portus::Reply listNotifications(HttpCall& call) {
    if (call.principal.anonymous()) throw HttpReject(401, "Authentication required");
    if (call.principal.role != "admin") throw HttpReject(403, "Forbidden");
    const auto status = call.request.query_first("status").value_or("failed");
    if (status != "pending" && status != "sent" && status != "failed" && status != "skipped")
        throw HttpReject(400, "status must be one of pending, sent, failed, skipped");
    const auto rows = call.db().query({R"sql(
        SELECT json_build_object('id', id, 'taskId', task_id, 'teamId', team_id, 'event', event, 'channel', channel,
            'dedupeKey', dedupe_key, 'payload', payload, 'status', status, 'attempts', attempts, 'lastError', last_error,
            'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
            'sentAt', to_char(sent_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))
        FROM task_notifications WHERE status = $1 ORDER BY created_at DESC LIMIT 200
        )sql", {status}, 200}, call.deadline);
    auto notifications = Json::array();
    for (const auto& row : rows) notifications.push_back(Json::parse(row.at(0).value()));
    return privateJson(Json::object({{"notifications", std::move(notifications)}}));
}
}

void addTaskRoutes(Area& area) {
    area.route("PUT", "/api/tasks/{id}", Guard::user(), putTask);
    area.route("GET", "/api/tasks/notifications", Guard::open(), listNotifications);
}
}
