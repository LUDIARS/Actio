// Domain: planning-support
#pragma once
#include "actio/area.hpp"

namespace actio::plansupport {
void registerSpecRoutes(Area& area);
void registerRevisionRoutes(Area& area);
void registerImplementationRoutes(Area& area);
}
