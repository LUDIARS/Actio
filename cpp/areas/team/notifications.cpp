// Domain: notification-delivery
#include "actio/team/notifications.hpp"
#include "actio/log.hpp"
#include "actio/team/ai_member.hpp"
#include "portus/id.hpp"
#include "task_notifications.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:c60d24f0 */
#include "contracts/ai_only_reason_contract.hpp" /* augur-inject:contract-predicate:f1535b19 */

namespace actio::team {
namespace {
using portus::Json;

portus::DbText text(const std::optional<std::string>& value) {
    return value ? portus::DbText(*value) : portus::DbText();
}

// Node tests ids and teams for truthiness, so an empty value counts as absent.
bool present(const std::optional<std::string>& value) { return value && !value->empty(); }

bool insert(portus::DbConnection& connection, portus::DbDeadline deadline, const Notification& notification,
            const std::optional<std::string>& skipped) {
    const auto id = portus::uuidv4();
    const auto payload = deliveryPayload(notification, taskFrontendUrl()).dump();
    return !connection.query({R"sql(
        INSERT INTO task_notifications(id,task_id,team_id,event,channel,dedupe_key,payload,status,attempts,last_error,created_at)
        VALUES($1,$2,$3,$4,$5,$6,$7::jsonb,$8,0,$9,date_trunc('milliseconds', clock_timestamp() AT TIME ZONE 'UTC'))
        ON CONFLICT(dedupe_key) DO NOTHING RETURNING id
        )sql", {id, text(notification.taskId), text(notification.teamId), notification.event,
                present(notification.teamId) ? "concordia" : "memoria", notification.dedupeKey, payload,
                skipped ? "skipped" : "pending", text(skipped)}, 1}, deadline).empty();
}
}

std::optional<std::string> aiOnlyReason(const std::vector<std::string>& recipientIds) { return ::augur::invoke_observed(::augur::ContractSpec{"C-192", "afe0d7a7", "areas/team/notifications.cpp:33"}, actio::contracts::ai_only_reason, [&]() -> std::optional<std::string> { /* augur-inject:contract-wrap:afe0d7a7 */
    std::string skipped;
    for (const auto& id : recipientIds) {
        if (!isAiMember(id)) return std::nullopt;
        if (!skipped.empty()) skipped += ", ";
        skipped += id;
    }
    if (recipientIds.empty()) return std::nullopt;
    return "recipient is an AI member (" + skipped + "); human notification was not sent";
}, recipientIds); /* augur-inject:contract-end:afe0d7a7 */ }

Json deliveryPayload(const Notification& notification, std::string frontendUrl) {
    while (frontendUrl.ends_with('/')) frontendUrl.pop_back();
    const bool forTeam = present(notification.teamId);
    const auto link = frontendUrl + (!notification.link.empty() ? notification.link
                                     : forTeam ? "/tasks/planning" : "/tasks");
    if (forTeam) {
        return Json::object({{"kind", "task-kanban"}, {"title", notification.title},
                             {"body", link + "\n\n" + notification.body}});
    }
    auto payload = Json::object({{"title", notification.title}, {"body", notification.body}, {"url", link},
                                 {"source", "actio"}, {"event", notification.event}});
    if (present(notification.taskId)) payload.set("task_id", *notification.taskId);
    return payload;
}

std::size_t enqueueNotifications(portus::DbConnection& connection, portus::DbDeadline deadline,
                                 const std::vector<Notification>& notifications) {
    std::size_t queued = 0;
    for (const auto& notification : notifications) {
        const auto skipped = aiOnlyReason(notification.recipientIds);
        if (insert(connection, deadline, notification, skipped) && !skipped) ++queued;
    }
    return queued;
}

void enqueueNotificationsSafely(portus::DbConnection& connection, portus::DbDeadline deadline,
                                const std::vector<Notification>& notifications) noexcept {
    try {
        enqueueNotifications(connection, deadline, notifications);
    } catch (const std::exception& error) {
        logWarn(std::string("[task-notify] 通知を送信箱に積めませんでした: ") + error.what());
    }
}
}
