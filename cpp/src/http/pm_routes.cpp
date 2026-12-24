// Domain: project-management
// PM reads and edits. Every signed-in user may use every project (task-visibility.md, section 5).
// Creation, synchronization and analysis are in cpp/areas/pm.
#include "core_areas.hpp"
#include "pm_conflict_write.hpp"
#include "pm_critical_path.hpp"
#include "pm_decomposition_read.hpp"
#include "pm_project_read.hpp"
#include "pm_project_write.hpp"
#include "pm_reminders.hpp"
#include "pm_resource_read.hpp"
#include "pm_task_validation_write.hpp"
#include "write_body.hpp"

namespace actio {
namespace {
using portus::Json;
using Read = Json (*)(portus::DbConnection&, portus::DbDeadline, std::string_view);

HttpHandler byId(Read read, const char* missing = "Project not found") {
    return [read, missing](HttpCall& call) {
        const auto found = read(call.db(), call.deadline, call.request.params.at("id").as_string());
        if (found.is_null()) throw HttpReject(404, missing);
        return privateJson(found);
    };
}

template<class Write>
HttpHandler edit(Write write) {
    return [write](HttpCall& call) {
        const auto input = parseWriteBody(call.request.body);
        return privateJson(write(call, call.request.params.at("id").as_string(), input));
    };
}
}

void addPmRoutes(Area& area) {
    area.route("GET", "/api/pm/projects", Guard::user(),
               [](HttpCall& call) { return privateJson(listPmProjects(call.db(), call.deadline)); });
    area.route("GET", "/api/pm/projects/{id}", Guard::user(), byId(readPmProject));
    area.route("PUT", "/api/pm/projects/{id}", Guard::user(), edit([](HttpCall& call, const std::string& id, const Json& input) {
        return updatePmProject(call.db(), call.deadline, id, input, call.services.setting("ACTIO_CONFIG_KEY"));
    }));
    area.route("GET", "/api/pm/projects/{id}/tasks", Guard::user(), byId(listPmTasks));
    area.route("GET", "/api/pm/projects/{id}/conflicts", Guard::user(), byId(listPmConflicts));
    area.route("POST", "/api/pm/conflicts/{id}/resolve", Guard::user(), edit([](HttpCall& call, const std::string& id, const Json& input) {
        return resolvePmConflict(call.db(), call.deadline, id, input);
    }));
    area.route("GET", "/api/pm/projects/{id}/reminders", Guard::user(), byId(readPmReminders));
    area.route("PUT", "/api/pm/projects/{id}/reminders", Guard::user(), edit([](HttpCall& call, const std::string& id, const Json& input) {
        return updatePmReminders(call.db(), call.deadline, id, input);
    }));
    area.route("POST", "/api/pm/projects/{id}/reminders/test", Guard::user(), byId(previewPmReminders));
    area.route("GET", "/api/pm/projects/{id}/analytics/critical-path", Guard::user(), byId(readPmCriticalPath));
    area.route("GET", "/api/pm/projects/{id}/analytics/decomposition", Guard::user(), byId(readPmDecomposition));
    area.route("GET", "/api/pm/tasks/{id}", Guard::user(), byId(readPmTask, "Task not found"));
    area.route("GET", "/api/pm/tasks/{id}/history", Guard::user(), byId(readPmTaskHistory));
    area.route("GET", "/api/pm/tasks/{id}/validation", Guard::user(), byId(readPmTaskValidation, "No validation found"));
    area.route("POST", "/api/pm/tasks/{id}/validate", Guard::user(), byId(validatePmTask, "Task not found"));
}
}
