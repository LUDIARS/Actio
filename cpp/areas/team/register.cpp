#include "actio/area.hpp"
#include "actio/team/ledger.hpp"
#include "routes.hpp"
#include "task_notifications.hpp"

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
}
}
