// Domain: notification-delivery
#pragma once
#include <functional>
#include <string>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Queue notifications for a committed task mutation using the existing outbox.
void queueTaskNotifications(portus::DbConnection& connection, portus::DbDeadline deadline,
                            const portus::Json& before, const portus::Json& after);

// What the task routes need from Services, which they do not have. The team area sets it at registration, before
// requests are served; the last registration in the process wins.
struct TaskHooks {
    // Follows a committed update.
    std::function<void(const portus::Json& before, const portus::Json& after)> updated;
    // FRONTEND_URL, the base of the links in a notification.
    std::function<std::string()> frontendUrl;
};
void setTaskHooks(TaskHooks hooks);
// Tell the hook about a committed update. Never throws: the task change already stands.
void observeTaskUpdate(const portus::Json& before, const portus::Json& after) noexcept;
// Empty when no hook or no value is set.
std::string taskFrontendUrl();
}
