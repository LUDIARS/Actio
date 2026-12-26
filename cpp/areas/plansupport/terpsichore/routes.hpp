// Domain: planning-support
#pragma once
#include <memory>
#include "actio/area.hpp"

namespace actio::plansupport {
class DelegationFollower;
void registerGuidanceRoutes(Area& area);
// With Services::delegations a batch goes over the service link and the follower keeps its row; otherwise over HTTP.
void registerExecutionRoutes(Area& area, const std::shared_ptr<DelegationFollower>& follower);
// A failed assessment as the planning routes report it: 404 for an unknown sprint, 409 for a stale reference.
portus::Json assessTeam(const portus::Json& input, const portus::Json& tasks, const portus::Json& sprints);
// Hono's bodyLimit on every support route.
inline constexpr std::size_t supportBodyLimit = 1'048'576;
}
