// Domain: project-management
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json listPmTasks(portus::DbConnection&, portus::DbDeadline, std::string_view project);
portus::Json readPmTask(portus::DbConnection&, portus::DbDeadline, std::string_view task);
portus::Json readPmTaskHistory(portus::DbConnection&, portus::DbDeadline, std::string_view task);
portus::Json readPmTaskValidation(portus::DbConnection&, portus::DbDeadline, std::string_view task);
portus::Json listPmConflicts(portus::DbConnection&, portus::DbDeadline, std::string_view project);
}
