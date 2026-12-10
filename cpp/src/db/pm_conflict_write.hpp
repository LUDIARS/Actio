#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json resolvePmConflict(portus::DbConnection& connection, portus::DbDeadline deadline,
                               std::string_view id, const portus::Json& input);
}
