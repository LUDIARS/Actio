// Domain: planning-support
#pragma once
#include "actio/area.hpp"

namespace actio::plansupport {
void registerGuidanceRoutes(Area& area);
void registerExecutionRoutes(Area& area);
// A failed assessment as the planning routes report it: 404 for an unknown sprint, 409 for a stale reference.
portus::Json assessTeam(const portus::Json& input, const portus::Json& tasks, const portus::Json& sprints);
// Hono's bodyLimit on every support route.
inline constexpr std::size_t supportBodyLimit = 1'048'576;
}
