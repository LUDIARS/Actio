// The WebSocket side of groups (src/ws/commands/group.ts). Names come from the user directory here, unlike REST.
#include "group_commands.hpp"
#include "group_routes.hpp"
#include "groups.hpp"
#include "support.hpp"
#include "transaction.hpp"
#include "write_input.hpp"

namespace actio::collab {
namespace {
using portus::Json;

std::string requiredId(const Json& payload, std::string_view key) {
    const auto& value = payload.at(key);
    if (!validString(value) || value.as_string().empty()) throw WriteError(std::string(key) + " is required");
    return value.as_string();
}

// Look names up after the transaction, because the directory may ask Cernere.
std::string displayName(Call& call, std::string_view user) {
    call.releaseDb();
    auto name = call.services.users->find(user).name;
    return name.empty() ? std::string(unknown_name) : name;
}

struct Change {
    std::string group;
    std::vector<std::string> recipients;
};

Json create(Call& call, const Json& payload) {
    const auto id = inTransaction(call, [&](Session db) { return createGroup(db, call.principal.id, payload); });
    call.services.activity->write(call.principal.id, displayName(call, call.principal.id), "グループ作成",
                                  "グループ「" + payload.at("name").as_string() + "」が追加されました");
    return Json::object({{"groupId", id}, {"message", "Group created"}});
}

Json join(Call& call, const Json& payload) {
    const auto group = requiredId(payload, "groupId");
    const auto change = inTransaction(call, [&](Session db) {
        auto name = joinGroup(db, group, call.principal.id);
        return Change{std::move(name), otherMembers(db, group, call.principal.id)};
    });
    const auto user = displayName(call, call.principal.id);
    call.services.activity->write(call.principal.id, user, "グループ参加", "グループ「" + change.group + "」に参加しました");
    call.services.push->notify(change.recipients, "group.member_joined",
        Json::object({{"groupId", group}, {"userId", call.principal.id}, {"userName", user}}));
    return Json::object({{"message", "Joined group"}});
}

Json leave(Call& call, const Json& payload) {
    const auto group = requiredId(payload, "groupId");
    const auto change = inTransaction(call, [&](Session db) {
        auto name = leaveGroup(db, group, call.principal.id);
        return Change{std::move(name), otherMembers(db, group, call.principal.id)};
    });
    const auto user = displayName(call, call.principal.id);
    call.services.activity->write(call.principal.id, user, "グループ脱退", "グループ「" + change.group + "」から脱退しました");
    call.services.push->notify(change.recipients, "group.member_left",
        Json::object({{"groupId", group}, {"userId", call.principal.id}, {"userName", user}}));
    return Json::object({{"message", "Left group"}});
}

// The migrated schedule and event commands, with the activity log Node writes for the two that create a row.
Json changeSchedule(Call& call, std::string_view action, const Json& payload) {
    // runLocalGroupCommand acts as the local owner, so nobody else may reach it.
    if (!call.principal.localOwner()) throw WriteError("Not a member", 403);
    const auto result = runLocalGroupCommand(call.db(), call.deadline, action, payload);
    if (action == "create_schedule" || action == "create_event") {
        const char* kind = action == "create_event" ? "グループ個別予定「" : "グループ予定「";
        call.services.activity->write(call.principal.id, displayName(call, call.principal.id), "グループ予定追加",
                                      kind + payload.at("title").as_string() + "」が追加されました");
    }
    call.services.push->notify(result.recipients, result.notification.at("event").as_string(),
                               result.notification.at("payload"));
    return result.response;
}
}

void addGroupCommands(Area& area) {
    // These take precedence over the same four commands built into WebSocketService.
    for (const char* action : {"create_schedule", "create_event", "update_event", "delete_event"})
        area.command("group", action, [action](Call& call, const Json& payload) { return changeSchedule(call, action, payload); });
    area.command("group", "create", create);
    area.command("group", "join", join);
    area.command("group", "leave", leave);
}
}
