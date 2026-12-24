// Domain: realtime-channel
#include "group_commands.hpp"
#include <algorithm>
#include <array>
#include "all_rows.hpp"
#include "group_events.hpp"
#include "group_schedule.hpp"
#include "protocol.hpp"
#include "portus/util.hpp"
#include "write_input.hpp"
#include "portus/postgres_transaction.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:9a973a21 */
#include "../../contracts/ws_recipients_contract.hpp" /* augur-inject:contract-predicate:591f5050 */

namespace actio {
namespace {
using portus::Json;
using portus::DbConnection;
using portus::DbDeadline;

constexpr std::array<std::string_view, 4> commands{
    "create_schedule", "create_event", "update_event", "delete_event"
};

std::string_view requiredId(const Json& payload, std::string_view key) {
    const auto& value = payload.at(key);
    if (!validString(value) || value.as_string().empty())
        throw WriteError(std::string(key) + " is required");
    return value.as_string();
}

GroupCommandResult applyCommand(DbConnection& connection, DbDeadline deadline, std::string_view user, std::string_view userName,
                                std::string_view action, const Json& payload, std::string_view group) {
    const auto now = portus::now_ms();
    if (action == "create_schedule") {
        const auto schedule = createGroupSchedule(connection, deadline, group, user, payload);
        return {Json::object({{"schedule", schedule}}),
            wsNotification("group.schedule_created", Json::object({
                {"groupId", group}, {"schedule", schedule}, {"createdBy", userName}
            }), now), {}};
    }
    if (action == "create_event") {
        const auto event = createGroupEvent(connection, deadline, group, user, payload);
        return {Json::object({{"event", event}}),
            wsNotification("group.event_created", Json::object({
                {"groupId", group}, {"event", event}, {"createdBy", userName}
            }), now), {}};
    }
    const auto id = requiredId(payload, "eventId");
    if (action == "update_event") {
        requireGroupEvent(connection, deadline, group, id);
        const auto event = updateGroupEvent(connection, deadline, group, id, payload);
        return {Json::object({{"event", event}}),
            wsNotification("group.event_updated", Json::object({{"groupId", group}, {"event", event}}), now), {}};
    }
    const auto title = deleteGroupEventTitle(connection, deadline, group, id);
    return {Json::object({{"deleted", id}}),
        wsNotification("group.event_deleted", Json::object({
            {"groupId", group}, {"eventId", id}, {"title", title}
        }), now), {}};
}

std::vector<std::string> readMemberIds(DbConnection& connection, DbDeadline deadline, std::string_view group) {
    auto rows = readAllRows(connection, deadline, "SELECT DISTINCT user_id FROM group_members WHERE group_id = $1",
                            {group}, shortRows);
    std::vector<std::string> members;
    members.reserve(rows.size());
    for (auto& row : rows) members.push_back(std::move(row.at(0).value()));
    return members;
}
}

bool isGroupScheduleCommand(std::string_view action) {
    return std::ranges::find(commands, action) != commands.end();
}

std::vector<std::string> groupPushRecipients(const std::vector<std::string>& members, std::string_view actor) { return ::augur::invoke_observed(::augur::ContractSpec{"C-67", "70050043", "src/ws/group_commands.cpp:76"}, actio::contracts::ws_recipients_contract, [&]() -> std::vector<std::string> { /* augur-inject:contract-wrap:70050043 */
    std::vector<std::string> recipients;
    for (const auto& member : members) {
        if (!member.empty() && member != actor) recipients.push_back(member);
    }
    std::ranges::sort(recipients);
    recipients.erase(std::unique(recipients.begin(), recipients.end()), recipients.end());
    return recipients;
}, members, actor); /* augur-inject:contract-end:70050043 */ }

GroupCommandResult runGroupCommand(DbConnection& connection, DbDeadline deadline, std::string_view user,
                                   std::string_view userName, std::string_view action, const Json& payload) {
    if (!isGroupScheduleCommand(action)) throw WriteError("Unknown group command");
    const auto group = requiredId(payload, "groupId");
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        requireGroupMember(connection, deadline, group, user);
        auto result = applyCommand(connection, deadline, user, userName, action, payload, group);
        // Resolve the authoritative recipients before commit so a lookup failure rolls back the write.
        result.recipients = groupPushRecipients(readMemberIds(connection, deadline, group), user);
        return result;
    });
}
}
