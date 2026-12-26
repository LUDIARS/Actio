// Domain: planning-support
#include "delegation/follower.hpp"
#include "praeforma/routes.hpp"
#if ACTIO_HAS_TERPSICHORE
#include "terpsichore/routes.hpp"
#endif

namespace actio {
void register_plansupport(Area& area) {
    plansupport::registerSpecRoutes(area);
    plansupport::registerRevisionRoutes(area);
    plansupport::registerImplementationRoutes(area);
    const auto follower = std::make_shared<plansupport::DelegationFollower>();
    const auto follow = [follower](Call& call) { follower->follow(call, plansupport::DelegationFollower::Watch::Renew); };
    area.atStart("delegation", follow);
    area.every("delegation", std::chrono::minutes(1), follow);
#if ACTIO_HAS_TERPSICHORE
    plansupport::registerGuidanceRoutes(area);
    plansupport::registerExecutionRoutes(area, follower);
#endif
}
}
