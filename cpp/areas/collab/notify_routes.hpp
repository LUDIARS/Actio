// Domain: notification-delivery
#pragma once
#include "actio/area.hpp"

namespace actio::collab {
// The same 19 routes under /api/m5 and /api/webhooks.
void addNotifyRoutes(Area& area);
}
