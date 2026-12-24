// Domain: sprint-human-gates
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
std::string createBacklogGroup(portus::DbConnection& connection, portus::DbDeadline deadline,
                               std::string_view actor, std::string_view team, const portus::Json& input);
}
