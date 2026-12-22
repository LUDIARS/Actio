#pragma once
#include "actio/area.hpp"

namespace actio::team {
void addAiMemberRoutes(Area& area);
// PUT /api/tasks/{id} and the outbox listing for administrators.
void addTaskRoutes(Area& area);
}
