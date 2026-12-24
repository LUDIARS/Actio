// Domain: external-modules
#pragma once
#include <memory>
#include "portus/db.hpp"
#include "portus/http.hpp"

namespace actio {
// Register the API-key routes under /api/external for calendar events, schedules and reminders.
// Clients authenticate with X-API-Client-ID / X-API-Client-Secret instead of the local owner check.
void addExternalScheduleRoutes(portus::HttpServerOptions& options, std::shared_ptr<portus::DbPool> pool);
}
