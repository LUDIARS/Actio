// Domain: external-modules
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json publicIssueTasks(portus::DbConnection& connection, portus::DbDeadline deadline,
                              std::string_view project);
void attachPublicBountyStatuses(portus::DbConnection& connection, portus::DbDeadline deadline,
                                std::string_view project, portus::Json& reports);
}
