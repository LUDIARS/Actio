#pragma once
// PM changes as outbox entries (modules/pm/domain/notifications.ts). PM projects have no team, so every
// entry goes to Memoria.
#include <optional>
#include <span>
#include <string>
#include <vector>
#include "database.hpp"
#include "portus/json.hpp"

namespace actio::pm {
struct Notification {
    std::string event;
    std::optional<std::string> task;
    std::string title;
    std::string body;
    std::string dedupeKey;
    std::string link;
};
struct TaskRef {
    std::string id;
    std::string project;
    std::string title;
};

Notification taskCreated(const TaskRef& task, std::string_view version);
// One external change. New assignees are announced separately. changeType is updated, closed or reopened.
std::vector<Notification> externalChange(const TaskRef& task, const portus::Json& base, const portus::Json& external,
                                         std::string_view changeType, std::span<const std::string> fields,
                                         std::string_view version);
enum class ConflictNews { Pending, AutoMerged, ModelMerged, ForcedExternal };
Notification conflictNews(ConflictNews kind, const TaskRef& task, std::string detail, std::string_view version);
Notification writebackNews(bool ok, const TaskRef& task, std::string detail, std::string_view version);
Notification deadlineNews(bool overdue, const TaskRef& task, std::string_view dueDate, std::string_view today);
Notification dailyReport(std::string_view project, std::string_view name, std::string_view today, std::string summary);

portus::Json deliveryPayload(const Notification& notification, std::string frontendUrl);
// Queue once per dedupe key. Delivery is ancillary: a failure is logged and never reaches the caller.
void enqueue(Database& database, std::span<const Notification> notifications);

std::string joined(std::span<const std::string> values);
}
