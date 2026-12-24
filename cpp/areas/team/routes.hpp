// Domain: team-management
#pragma once
#include "actio/area.hpp"

namespace actio::team {
void addAiMemberRoutes(Area& area);
// PUT /api/tasks/{id} and the outbox listing for administrators.
void addTaskRoutes(Area& area);
// Sprint transfers between teams, and the sprint summary of a Concordia project.
void addPlanningRoutes(Area& area);
}
