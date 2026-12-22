#include "external_area.hpp"
#include "group_routes.hpp"

namespace actio {
void register_collab(Area& area) {
    collab::addGroupRoutes(area);
    collab::addGroupCommands(area);
    collab::addApiClientRoutes(area);
    collab::addExternalRoutes(area);
}
}
