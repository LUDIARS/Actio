#pragma once
#include "actio/area.hpp"

namespace actio::collab {
// The same 19 routes under /api/m5 and /api/webhooks, as src/app.ts mounts one router twice.
void addNotifyRoutes(Area& area);
}
