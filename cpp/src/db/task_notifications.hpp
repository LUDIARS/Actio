#pragma once
#include <functional>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Queue notifications for a committed task mutation using the existing outbox.
void queueTaskNotifications(portus::DbConnection& connection, portus::DbDeadline deadline,
                            const portus::Json& before, const portus::Json& after);

using TaskObserver = std::function<void(const portus::Json& before, const portus::Json& after)>;
// The task routes have no Services, so the team area registers what follows a committed update. The last
// registration in the process wins. Register before requests are served.
void setTaskObserver(TaskObserver observer);
// Tell the observer about a committed update. Never throws: the task change already stands.
void observeTaskUpdate(const portus::Json& before, const portus::Json& after) noexcept;
}
