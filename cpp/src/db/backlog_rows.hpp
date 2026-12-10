#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json listBacklogRows(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view team);
portus::Json lockBacklogRows(portus::DbConnection& connection, portus::DbDeadline deadline,
                            std::string_view team, const portus::Json& ids);
portus::Json readPlanningRows(portus::DbConnection& connection, portus::DbDeadline deadline,
                              std::string_view team, const std::string& pagedSql,
                              portus::Json (*project)(portus::Json) = nullptr);
}
