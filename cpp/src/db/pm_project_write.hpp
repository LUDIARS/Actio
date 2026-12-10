#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json createPmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             const portus::Json& input);
portus::Json updatePmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             std::string_view id, const portus::Json& input);
}
