#include "actio/area.hpp"
#include "scrum_master/boundary.hpp"
#include "scrum_master/role_routes.hpp"

namespace actio {
void register_sprint(Area& area) {
    // Order 500: inside the security headers, around every route including the older ones.
    area.middleware(500, sprint::scrumMasterBoundary);
    sprint::addScrumMasterRoleRoutes(area);
}
}
