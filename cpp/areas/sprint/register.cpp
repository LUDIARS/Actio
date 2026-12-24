// Domain: sprint-human-gates
#include "actio/area.hpp"
#include "scrum_master/boundary.hpp"
#include "scrum_master/role_routes.hpp"
#if ACTIO_HAS_TERPSICHORE
#include "actio/access/cernere.hpp"
#include "terpsichore/autonomous/job.hpp"
#include "terpsichore/autonomous/routes.hpp"
#include "terpsichore/dialogue/cycle.hpp"
#include "terpsichore/phase_routes.hpp"
#endif

namespace actio {
void register_sprint(Area& area) {
    // Order 500: inside the security headers, around every route including the older ones.
    area.middleware(500, sprint::scrumMasterBoundary);
    sprint::addScrumMasterRoleRoutes(area);
#if ACTIO_HAS_TERPSICHORE
    sprint::addPhaseRoutes(area);
    sprint::addAutonomousRoutes(area);
    // Every step has its own deadline (jobStep), so a pass is not bounded as a whole.
    area.every("sprint-gates", std::chrono::seconds(30), [](Call& call) {
        sprint::runSprintGates(call, [](Call& current, const std::string& discordId) {
            return access::resolveDiscordUser(current.services, discordId);
        });
    }, true, std::chrono::minutes(10));
    area.every("autonomous-sprint", std::chrono::seconds(30), sprint::runAutonomousSprints, true, std::chrono::minutes(10));
#endif
}
}
