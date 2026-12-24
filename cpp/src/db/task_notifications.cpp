// Domain: notification-delivery
#include "task_notifications.hpp"
#include <memory>
#include <mutex>
#include "actio/log.hpp"
#include "actio/team/notifications.hpp"

namespace actio {
namespace {
using portus::Json;

std::mutex hooksMutex;
std::shared_ptr<const TaskHooks> taskHooks;

std::shared_ptr<const TaskHooks> currentHooks() {
    const std::lock_guard lock(hooksMutex);
    return taskHooks;
}

int priorityRank(std::string_view priority) {
    if (priority == "critical") return 3;
    if (priority == "high") return 2;
    return priority == "medium" ? 1 : 0;
}

std::string executorLabel(const Json& task) {
    if (task.at("executorType") != Json("ai")) return "人間";
    const auto& executor = task.at("aiExecutor").as_string();
    return executor.empty() ? "AI (未割り当て)" : "AI (" + executor + ')';
}

std::optional<std::string> optionalText(const Json& value) {
    return value.is_string() ? std::optional(value.as_string()) : std::nullopt;
}

team::Notification notification(const Json& task, std::string_view event, const std::string& suffix,
                                std::vector<std::string> recipients, std::string title, std::string body) {
    const auto& id = task.at("id").as_string();
    return {std::string(event), id, optionalText(task.at("teamId")), std::move(recipients), std::move(title),
            std::move(body), std::string(event) + ':' + id + suffix + ':' + task.at("updatedAt").as_string(), {}};
}

// The people a change concerns: the assignee, or the owner of an unassigned task.
std::vector<std::string> responsible(const Json& task) {
    const auto& person = task.at("assigneeId").is_null() ? task.at("ownerId") : task.at("assigneeId");
    return person.as_string().empty() ? std::vector<std::string>{} : std::vector{person.as_string()};
}

std::vector<std::string> ownerAndAssignee(const Json& task) {
    std::vector<std::string> people;
    for (const auto* key : {"ownerId", "assigneeId"}) {
        const auto& person = task.at(key).as_string();
        if (!person.empty() && (people.empty() || people.front() != person)) people.push_back(person);
    }
    return people;
}

std::vector<team::Notification> changeNotifications(const Json& before, const Json& after) {
    std::vector<team::Notification> changes;
    const auto& title = after.at("title").as_string();
    const auto& assignee = after.at("assigneeId");
    if (!assignee.as_string().empty() && assignee != before.at("assigneeId") && assignee != after.at("ownerId"))
        changes.push_back(notification(after, "task.assigned", ':' + assignee.as_string(), {assignee.as_string()},
            "担当が割り当てられました: " + title, "作業者: " + executorLabel(after)));
    if (before.is_null()) return changes;
    if (before.at("status") != Json("done") && after.at("status") == Json("done"))
        changes.push_back(notification(after, "task.completed", {}, ownerAndAssignee(after),
            "タスクが完了しました: " + title, "作業者: " + executorLabel(after)));
    const auto& previous = before.at("priority").as_string();
    const auto& current = after.at("priority").as_string();
    if (priorityRank(current) > priorityRank(previous))
        changes.push_back(notification(after, "task.priority_raised", ':' + current, responsible(after),
            "優先度が上がりました: " + title, previous + " → " + current));
    if (before.at("executorType") != after.at("executorType") || before.at("aiExecutor") != after.at("aiExecutor"))
        changes.push_back(notification(after, "task.executor_changed",
            ':' + after.at("executorType").as_string() + ':' + after.at("aiExecutor").as_string(), responsible(after),
            "作業者が変わりました: " + title, executorLabel(before) + " → " + executorLabel(after)));
    return changes;
}
}

void queueTaskNotifications(portus::DbConnection& connection, portus::DbDeadline deadline,
                            const Json& before, const Json& after) {
    team::enqueueNotificationsSafely(connection, deadline, changeNotifications(before, after));
}

void setTaskHooks(TaskHooks hooks) {
    const std::lock_guard lock(hooksMutex);
    taskHooks = std::make_shared<const TaskHooks>(std::move(hooks));
}

void observeTaskUpdate(const Json& before, const Json& after) noexcept {
    try {
        const auto hooks = currentHooks();
        if (hooks && hooks->updated) hooks->updated(before, after);
    } catch (const std::exception&) {
        logWarn("[task-notify] could not record a task update");
    }
}

std::string taskFrontendUrl() {
    const auto hooks = currentHooks();
    return hooks && hooks->frontendUrl ? hooks->frontendUrl() : std::string();
}
}
