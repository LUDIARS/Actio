// Domain: external-modules
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Insert a timetable schedule for the group with Node's defaults and return its row.
portus::Json createGroupSchedule(portus::DbConnection& connection, portus::DbDeadline deadline,
                                 std::string_view group, std::string_view author, const portus::Json& input);
}
