// Domain: project-management
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json pmReminderSettings(const portus::Json& stored);
portus::Json readPmReminders(portus::DbConnection& connection, portus::DbDeadline deadline,
                             std::string_view project);
portus::Json updatePmReminders(portus::DbConnection& connection, portus::DbDeadline deadline,
                               std::string_view project, const portus::Json& input);
portus::Json previewPmReminders(portus::DbConnection& connection, portus::DbDeadline deadline,
                                std::string_view project);
}
