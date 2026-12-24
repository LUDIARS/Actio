// Domain: task-modules
#pragma once
#include "actio/caller.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// A persisted task and whether this request inserted it.
struct TaskCreation {
    portus::Json task;
    bool created;
};
// Insert a task, or return the existing accessible row on a source replay.
TaskCreation createTask(portus::DbConnection& connection, portus::DbDeadline deadline,
                        const Caller& caller, const portus::Json& input);
// Update a task the caller owns or is assigned to, or any team task as an administrator.
portus::Json patchTask(portus::DbConnection& connection, portus::DbDeadline deadline,
                      const Caller& caller, std::string_view id, const portus::Json& input);
// Persist the lane-specific fields of an accessible team task.
portus::Json changeTaskLane(portus::DbConnection& connection, portus::DbDeadline deadline,
                           const Caller& caller, std::string_view id, const portus::Json& input);
}
