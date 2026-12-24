// Domain: planning-support
#include "praeforma/routes.hpp"
#if ACTIO_HAS_TERPSICHORE
#include "terpsichore/routes.hpp"
#endif

namespace actio {
void register_plansupport(Area& area) {
    plansupport::registerSpecRoutes(area);
    plansupport::registerRevisionRoutes(area);
    plansupport::registerImplementationRoutes(area);
#if ACTIO_HAS_TERPSICHORE
    plansupport::registerGuidanceRoutes(area);
    plansupport::registerExecutionRoutes(area);
#endif
}
}
