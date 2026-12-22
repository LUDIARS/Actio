#include "praeforma/routes.hpp"

namespace actio {
void register_plansupport(Area& area) {
    plansupport::registerSpecRoutes(area);
    plansupport::registerRevisionRoutes(area);
    plansupport::registerImplementationRoutes(area);
}
}
