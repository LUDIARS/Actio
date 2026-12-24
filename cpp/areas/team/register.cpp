// Domain: team-management
#include "actio/area.hpp"
#include "actio/team/ledger.hpp"
#include "routes.hpp"
#include "sync.hpp"
#include "task_notifications.hpp"
#include "task_notify.hpp"

namespace actio {
void register_team(Area& area) {
    // Weak, so the hooks of a finished App do nothing.
    const std::weak_ptr<Services> owner = area.sharedServices();
    setTaskHooks({
        .updated = [owner](const portus::Json& before, const portus::Json& after) {
            if (const auto services = owner.lock())
                team::recordLedgerEvent(*services, team::taskStatusLedgerEvent(before, after, "human"));
        },
        .frontendUrl = [owner] {
            const auto services = owner.lock();
            return services ? services->setting("FRONTEND_URL") : std::string();
        },
    });
    team::addAiMemberRoutes(area);
    team::addTaskRoutes(area);
    team::addPlanningRoutes(area);
    // Node refuses callers without a login below this whole prefix, so an unknown address there is a 401 before a 404.
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE"})
        area.route(method, "/api/tasks/{rest:*}", Guard::user(), [](HttpCall&) { return portus::text("404 Not Found", 404); });
    // Each scope, project list or delivery may wait 10 seconds for a silent service. The deadline covers the run.
    area.every("team-sync", std::chrono::minutes(10), team::runTeamSync, true, std::chrono::minutes(9));
    area.every("task-notify", std::chrono::minutes(1), team::runTaskNotify, true, std::chrono::minutes(10));
}
}
