// Domain: project-management
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json scorePmTask(const portus::Json& task, std::string_view validatedAt);
portus::Json validatePmTask(portus::DbConnection& connection, portus::DbDeadline deadline,
                            std::string_view taskId);
}
