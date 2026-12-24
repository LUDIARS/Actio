// Domain: service-runtime
#pragma once
#include "actio/area.hpp"

namespace actio {
void addTaskRoutes(Area& area);
void addIssueRoutes(Area& area);
void addTeamRoutes(Area& area);
void addSprintPlanRoutes(Area& area);
void addGroupEventRoutes(Area& area);
void addPmRoutes(Area& area);
}
