#include "actio/area.hpp"
#include "scrum_master/boundary.hpp"
#include "scrum_master/role_routes.hpp"
#if ACTIO_HAS_TERPSICHORE
#include "terpsichore/phase_routes.hpp"
#endif

namespace actio {
void register_sprint(Area& area) {
    // Order 500: inside the security headers, around every route including the older ones.
    area.middleware(500, sprint::scrumMasterBoundary);
    sprint::addScrumMasterRoleRoutes(area);
#if ACTIO_HAS_TERPSICHORE
    sprint::addPhaseRoutes(area);
#endif
}
}
