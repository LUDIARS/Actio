// Tasks and the caller's own categories (modules/task/routes.ts). Who sees which task: spec/feature/task-visibility.md.
#include <stdexcept>
#include "actio/caller.hpp"
#include "core_areas.hpp"
#include "task_categories.hpp"
#include "task_delete.hpp"
#include "task_read.hpp"
#include "task_write.hpp"
#include "write_body.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;

portus::Reply listTasks(HttpCall& call) try {
    const auto caller = callerOf(call);
    TaskListQuery input;
    try {
        input = parseTaskListQuery(call.request.query, caller);
    } catch (const std::invalid_argument& invalid) {
        throw HttpReject(400, invalid.what());
    }
    if (!input.team.empty() && !actsInTeam(call.db(), call.deadline, caller, input.team)) throw HttpReject(403, "Forbidden");
    return privateJson(input.currentSprint ? readCurrentSprintTasks(call.db(), call.deadline, input)
                                           : readTaskPage(call.db(), call.deadline, input));
} catch (const portus::DbTimeout&) {
    throw HttpReject(503, "Task list temporarily unavailable");
} catch (const portus::DbDisconnected&) {
    throw HttpReject(503, "Task list temporarily unavailable");
}

Json requireTask(HttpCall& call) {
    const auto id = call.param("id");
    auto task = id.empty() ? Json() : readTaskDetail(call.db(), call.deadline, id);
    if (task.is_null()) throw HttpReject(404, "Task not found");
    return task;
}

std::optional<std::string> optionalText(const Json& value) {
    return value.is_string() ? std::optional(value.as_string()) : std::nullopt;
}

portus::Reply readTask(HttpCall& call) {
    auto task = requireTask(call);
    if (!access::canViewTask(callerOf(call), task.at("ownerId").as_string(), optionalText(task.at("assigneeId")),
                             optionalText(task.at("teamId")))) throw HttpReject(403, "Forbidden");
    return privateJson(Json::object({{"task", std::move(task)}}));
}

portus::Reply postTask(HttpCall& call) {
    const auto input = parseWriteBody(call.request.body);
    auto result = createTask(call.db(), call.deadline, callerOf(call), input);
    return privateJson(Json::object({{"task", std::move(result.task)}}), result.created ? 201 : 200);
}

// Node serves PUT and PATCH with one handler, which answers 404 and 403 before it reads the body.
portus::Reply updateTask(HttpCall& call) {
    const auto caller = callerOf(call);
    const auto task = requireTask(call);
    if (!caller.owns(task) && !(caller.admin && !task.at("teamId").is_null())) throw HttpReject(403, "Forbidden");
    return privateJson(Json::object({{"task", patchTask(call.db(), call.deadline, caller, call.param("id"),
                                                        parseWriteBody(call.request.body))}}));
}

portus::Reply moveTask(HttpCall& call) {
    const auto input = parseWriteBodyOrNull(call.request.body);
    return privateJson(Json::object({{"task", changeTaskLane(call.db(), call.deadline, callerOf(call), call.param("id"), input)}}));
}
}

void addTaskRoutes(Area& area) {
    area.route("GET", "/api/tasks", Guard::user(), listTasks);
    area.route("GET", "/api/tasks/categories", Guard::user(), [](HttpCall& call) {
        return privateJson(readTaskCategories(call.db(), call.deadline, call.principal.id));
    });
    area.route("POST", "/api/tasks/categories", Guard::user(), [](HttpCall& call) {
        const auto input = parseWriteBody(call.request.body);
        return privateJson(registerTaskCategory(call.db(), call.deadline, call.principal.id, input), 201);
    });
    area.route("DELETE", "/api/tasks/categories/{name}", Guard::user(), [](HttpCall& call) {
        return privateJson(unregisterTaskCategory(call.db(), call.deadline, call.principal.id,
                                                  call.request.params.at("name").as_string()));
    });
    area.route("GET", "/api/tasks/{id}", Guard::user(), readTask);
    area.route("DELETE", "/api/tasks/{id}", Guard::user(), [](HttpCall& call) {
        return privateJson(deleteTask(call.db(), call.deadline, call.principal.id, call.param("id")));
    });
    area.route("POST", "/api/tasks", Guard::user(), postTask);
    area.route("PUT", "/api/tasks/{id}", Guard::user(), updateTask);
    area.route("PATCH", "/api/tasks/{id}", Guard::user(), updateTask);
    area.route("PATCH", "/api/tasks/{id}/lane", Guard::user(), moveTask);
}
}
