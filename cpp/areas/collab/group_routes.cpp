// The REST side of groups (modules/group/routes.ts). Group schedules and events are in concordia_routes.cpp.
#include "group_routes.hpp"
#include "groups.hpp"
#include "support.hpp"
#include "transaction.hpp"
#include "write_input.hpp"

namespace actio::collab {
namespace {
using portus::Json;

portus::Reply message(const std::string& text) { return privateJson(Json::object({{"message", text}})); }

void record(HttpCall& call, std::string_view action, const std::string& detail) {
    call.services.activity->write(call.principal.id, unknown_name, action, detail);
}

portus::Reply detail(HttpCall& call) {
    try {
        return privateJson(readGroupDetail(session(call), call.param("id"), call.principal.id));
    } catch (const portus::DbRejected& failure) {
        return privateJson(Json::object({{"error", "グループ情報の取得に失敗しました"}, {"detail", failure.what()}}), 500);
    }
}

portus::Reply create(HttpCall& call) {
    const auto& input = call.body();
    const auto id = inTransaction(call, [&](Session db) { return createGroup(db, call.principal.id, input); });
    record(call, "グループ作成", "グループ「" + input.at("name").as_string() + "」が追加されました");
    return privateJson(Json::object({{"groupId", id}, {"message", "Group created"}}), 201);
}

portus::Reply join(HttpCall& call) {
    const auto name = inTransaction(call, [&](Session db) { return joinGroup(db, call.param("id"), call.principal.id); });
    record(call, "グループ参加", "グループ「" + name + "」に参加しました");
    return message("Joined group");
}

portus::Reply leave(HttpCall& call) {
    const auto name = inTransaction(call, [&](Session db) { return leaveGroup(db, call.param("id"), call.principal.id); });
    record(call, "グループ脱退", "グループ「" + name + "」から脱退しました");
    return message("Left group");
}

portus::Reply invite(HttpCall& call) {
    const auto group = call.param("id");
    const auto name = inTransaction(call, [&](Session db) {
        auto managed = requireManagedGroup(db, group, call.principal.id, call.principal.role,
                                           "グループリーダーまたは管理者のみ招待できます");
        if (!truthy(call.body().at("userId"))) throw WriteError("userId is required");
        const auto target = textField(call.body(), "userId");
        if (db.connection.query({"SELECT 1 FROM users WHERE id = $1", {*target}, 1}, db.deadline).empty())
            throw WriteError("User not found", 404);
        inviteMember(db, group, *target);
        return managed;
    });
    // Node prints the retired users.name column, which is NULL for every row the current versions write.
    record(call, "グループ招待", "「null」をグループ「" + name + "」に招待しました");
    return message("null をグループに招待しました");
}

portus::Reply changeRole(HttpCall& call) {
    const auto group = call.param("id");
    const auto target = call.param("memberId");
    std::string role;
    const auto name = inTransaction(call, [&](Session db) {
        auto managed = requireManagedGroup(db, group, call.principal.id, call.principal.role,
                                           "グループリーダーまたは管理者のみロールを変更できます");
        role = changeMemberRole(db, group, target, call.body().at("role"));
        return managed;
    });
    record(call, "ロール変更", "「" + target + "」のロールを「" + role + "」に変更しました（グループ: " + name + "）");
    return message("ロールを " + role + " に変更しました");
}

portus::Reply readModules(HttpCall& call) {
    const auto db = session(call);
    const auto group = call.param("id");
    if (!memberRole(db, group, call.principal.id)) throw WriteError("Not a member", 403);
    // The group exists because group_members references it, and its list is always empty (see readGroupDetail).
    return privateJson(Json::object({{"enabledModules", Json::array()}}));
}

portus::Reply updateModules(HttpCall& call) {
    if (!canManageGroup(call.principal.role, memberRole(session(call), call.param("id"), call.principal.id)))
        throw WriteError("Permission denied", 403);
    requireModules(call.body());
    // Node's PostgreSQL schema has no enabled_modules column, so its UPDATE sets nothing and fails.
    refuseAsNode();
}
}

void addGroupRoutes(Area& area) {
    const std::string base = "/api/groups";
    area.route("GET", base + "/my", Guard::user(), [](HttpCall& call) {
        return privateJson(listMyGroups(session(call), call.principal.id));
    });
    area.route("GET", base + "/users/search", Guard::user(), [](HttpCall& call) {
        return privateJson(listInvitableUsers(session(call)));
    });
    area.route("GET", base + "/{id}", Guard::user(), detail);
    area.route("POST", base, Guard::user(), create);
    area.route("POST", base + "/{id}/join", Guard::user(), join);
    area.route("POST", base + "/{id}/leave", Guard::user(), leave);
    area.route("POST", base + "/{id}/invite", Guard::user(), invite);
    area.route("PUT", base + "/{id}/members/{memberId}/role", Guard::user(), changeRole);
    area.route("GET", base + "/{id}/modules", Guard::user(), readModules);
    area.route("PUT", base + "/{id}/modules", Guard::user(), updateModules);
}
}
