// Domain: autonomous-sprint
#pragma once
#include "actio/area.hpp"

namespace actio::sprint {
// /api/teams/{teamId}/planning/autonomous-sprint: people switch the loop on and off, dots steers it by API key.
void addAutonomousRoutes(Area& area);
}
