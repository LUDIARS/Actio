// Domain: project-management
#pragma once
#include <functional>
#include "notifications.hpp"
#include "project.hpp"

namespace actio::pm {
// The deadline warnings, overdue notices and daily report due at `now`. Dedupe keys limit them to once a day.
// Tasks are loaded only after the project's check time (server local time).
std::vector<Notification> projectReminders(const Project& project, std::int64_t now,
                                           const std::function<std::vector<portus::Json>()>& loadTasks);
}
