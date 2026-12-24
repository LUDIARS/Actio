// Domain: external-modules
#pragma once
#include "actio/area.hpp"

namespace actio::chat {
void addTeamRoutes(Area& area);
// Routes other programs call: Concordia's admission check and Discord's interactions.
void addCommandRoutes(Area& area);
}
