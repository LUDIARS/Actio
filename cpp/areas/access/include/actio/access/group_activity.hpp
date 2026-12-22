#pragma once
#include "actio/area.hpp"

namespace actio::access {
// The activity line Node writes for an added group event or timetable schedule. `answer` is what the caller got:
// {event: {...}} or {schedule: {...}}. Any other answer writes nothing.
void logGroupEntry(ActivityLog& log, std::string_view userName, const portus::Json& answer);

// Add that line to the two migrated HTTP routes. They know no Services until they move onto Identity, so the
// line is written around them.
void logGroupRoutes(portus::HttpServerOptions& options, const std::shared_ptr<Services>& services);
}
