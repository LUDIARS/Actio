#pragma once
// Tasks of an external project (modules/external-api/routes.ts). A task without project_id does not exist here.
#include <functional>
#include <string_view>
#include "portus/json.hpp"
#include "session.hpp"

namespace actio::collab {
// The project's tasks, newest first.
portus::Json listProjectTasks(Session db, std::string_view project);
portus::Json readProjectTask(Session db, std::string_view id);
portus::Json createProjectTask(Session db, const portus::Json& input);

struct ProjectTaskChange {
    portus::Json before;
    portus::Json after;
};
// Lock the task (404), then apply the body's status, priority and estimate. The body is read after the 404.
ProjectTaskChange updateProjectTask(Session db, std::string_view id,
                                    const std::function<const portus::Json&()>& body);
}
