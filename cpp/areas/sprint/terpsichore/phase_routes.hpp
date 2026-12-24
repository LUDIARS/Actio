// Domain: sprint-human-gates
#pragma once
#include "actio/area.hpp"

namespace actio::sprint {
// GET .../phase, PUT .../phase/context and POST .../phase/decisions, for people and for a declared scrum master.
void addPhaseRoutes(Area& area);
}
