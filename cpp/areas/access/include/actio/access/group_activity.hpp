// Domain: identity-access
#pragma once
#include "actio/area.hpp"

namespace actio::access {
// The activity line Node writes for an added group event or timetable schedule. `answer` is what the caller got:
// {event: {...}} or {schedule: {...}}. Any other answer writes nothing.
void logGroupEntry(ActivityLog& log, std::string_view user, std::string_view userName, const portus::Json& answer);
}
