// Domain: project-management
#pragma once
#include <optional>
#include "database.hpp"
#include "portus/json.hpp"

namespace actio::pm {
// PUT /api/pm/tasks/:taskId. The accepted fields, or Node's {error, issues} with the path of every bad field.
struct TaskInput {
    portus::Json patch = portus::Json::object();
    portus::Json issues = portus::Json::array();
};
TaskInput parseTaskInput(std::string_view body);
// The looser rules of the WebSocket command pm.update_task. Throws WriteError.
portus::Json socketTaskPatch(const portus::Json& payload);
// Save a local edit for the next write-back and return the task. A move to review collects evidence later.
portus::Json editTask(Services& services, const portus::Json& task, portus::Json patch);
}
