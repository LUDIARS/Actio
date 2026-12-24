// Domain: external-modules
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Return {reminders} of the user: pending ones by ascending remindAt, or all by descending remindAt.
portus::Json listReminders(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                           bool pendingOnly);
}
