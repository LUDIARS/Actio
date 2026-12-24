// Domain: notification-delivery
#pragma once
// The task_notifications outbox. The task-notify job delivers pending rows to Concordia (teams) or Memoria.
#include <optional>
#include <span>
#include <string>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::team {
struct Notification {
    std::string event;
    std::optional<std::string> taskId;
    std::optional<std::string> teamId;
    std::vector<std::string> recipientIds;
    std::string title;
    std::string body;
    // The same change is queued once per key.
    std::string dedupeKey;
    // A front-end path. Empty means the team's planning screen, or the personal task list.
    std::string link;
};

// Node's routeAiRecipients: why a notification addressed only to AI members is kept instead of sent.
std::optional<std::string> aiOnlyReason(std::span<const std::string> recipientIds);
// The document delivered later: a task-kanban card for Concordia, a notification for Memoria.
portus::Json deliveryPayload(const Notification& notification, std::string frontendUrl);

// Queue notifications as Node's enqueueNotifications and return how many wait for delivery. A row for AI members
// only is stored as `skipped` with its reason. Throws when the database does.
std::size_t enqueueNotifications(portus::DbConnection& connection, portus::DbDeadline deadline,
                                 std::span<const Notification> notifications);
// Node's enqueueNotificationsSafely: a failure leaves a warning, because the change it reports already stands.
void enqueueNotificationsSafely(portus::DbConnection& connection, portus::DbDeadline deadline,
                                std::span<const Notification> notifications) noexcept;
}
