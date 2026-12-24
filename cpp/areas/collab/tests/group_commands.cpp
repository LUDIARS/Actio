// Domain: group-collaboration
// Groups over WebSocket: the wording of each refusal and who is told.
#include "tests/fixture.hpp"

namespace {
using fixture::Json;
using fixture::require;

Json group(const char* id) { return Json::object({{"groupId", id}}); }

void answer(const portus::DbQuery& query, portus::DbResult& result) {
    const auto& p = query.params;
    if (query.sql.starts_with("SELECT name FROM groups")) {
        if (p.at(0) != "missing") result.append({"Open"});
    } else if (query.sql.starts_with("INSERT INTO group_members")) {
        if (p.at(1) != "joined") result.append({p.at(0)});
    } else if (query.sql.starts_with("DELETE FROM group_members")) {
        if (p.at(0) == "joined") result.append({"m"});
    } else if (query.sql.starts_with("SELECT user_id FROM group_members")) {
        for (const char* user : {"me", "b", "a"}) result.append({user});
    }
}

void check() {
    fixture::App app;
    app.pool->answer = answer;
    require(app.run("create", Json::object()) == Json("name is required"), "create differs");
    for (const char* action : {"join", "leave"}) {
        require(app.run(action, Json()) == Json("groupId is required")
            && app.run(action, group("")) == Json("groupId is required"), "missing group differs");
    }
    require(app.run("join", group("missing")) == Json("Group not found")
        && app.run("join", group("joined")) == Json("Already a member")
        && app.run("leave", group("open")) == Json("Not a member"), "refusal differs");
    require(app.pushes.empty() && app.log->lines.empty() && app.pool->commits == 0, "a refused command had effects");

    require(app.run("create", Json::object({{"name", "New"}})).at("message") == Json("Group created")
        && app.pushes.empty(), "create differs");
    require(app.run("join", group("open")) == Json::object({{"message", "Joined group"}})
        && app.run("leave", group("joined")) == Json::object({{"message", "Left group"}}), "answer differs");
    require(app.pushes.size() == 2, "notification lost");
    const char* events[] = {"group.member_joined", "group.member_left"};
    const char* groups[] = {"open", "joined"};
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& [users, message] = app.pushes.at(i);
        require(users == std::vector<std::string>{"a", "b"} && message.at("event") == Json(events[i])
            && message.at("payload") == Json::object({{"groupId", groups[i]}, {"userId", "me"}, {"userName", "user-me"}}),
            "notification differs");
    }
    require(app.log->lines == std::vector<std::string>{
        "me|user-me|グループ作成|グループ「New」が追加されました",
        "me|user-me|グループ参加|グループ「Open」に参加しました",
        "me|user-me|グループ脱退|グループ「Open」から脱退しました"}, "activity log differs");

    // The schedule commands act as the local owner, so a token login must not reach them.
    require(app.run("create_event", Json::object({{"groupId", "open"}, {"title", "T"}, {"date", "2027-01-01"}}))
        == Json("Not a member"), "a token login acted as the owner");
}

void checkManagement() {
    fixture::App app;
    app.pool->answer = [](const portus::DbQuery& query, portus::DbResult& result) {
        const auto& p = query.params;
        if (query.sql.starts_with("SELECT role FROM group_members")) {
            if (p.at(1) == "boss") result.append({"owner"});
            else if (p.at(0) == "led" && p.at(1) != "nobody") result.append({p.at(1) == "me" ? "leader" : "member"});
        } else {
            answer(query, result);
        }
    };
    const auto payload = [](const char* group, const char* target, Json role = {}) {
        return Json::object({{"groupId", group}, {"targetUserId", target}, {"role", std::move(role)}});
    };
    for (const char* action : {"invite", "update_member_role"}) {
        require(app.run(action, group("")) == Json("groupId is required")
            && app.run(action, group("led")) == Json("targetUserId is required")
            && app.run(action, payload("missing", "a")) == Json("Group not found"), "refusal order differs");
    }
    require(app.run("invite", payload("open", "a")) == Json("グループリーダーまたは管理者のみ招待できます")
        && app.run("update_member_role", payload("open", "a")) == Json("グループリーダーまたは管理者のみロールを変更できます")
        && app.run("update_modules", group("open")) == Json("Permission denied")
        && app.run("update_modules", group("led")) == Json("enabledModules must be an array"), "permission differs");
    require(app.run("update_member_role", payload("led", "nobody", "x")) == Json("role は leader/member のいずれかを指定してください")
        && app.run("update_member_role", payload("led", "nobody", "member")) == Json("対象メンバーが見つかりません")
        && app.run("update_member_role", payload("led", "boss", "member")) == Json("オーナーのロールは変更できません"), "role check differs");
    require(app.pushes.empty() && app.log->lines.empty() && app.pool->commits == 0, "a refused command had effects");
    app.identity->principal.role = "admin";
    require(app.run("update_modules", group("open")) == Json("enabledModules must be an array"), "an admin was refused");
    app.identity->principal.role = "general";

    require(app.run("invite", payload("led", "guest")).at("message") == Json("user-guest をグループに招待しました")
        && app.run("update_member_role", payload("led", "guest", "leader")).at("message") == Json("ロールを leader に変更しました"),
        "answer differs");
    require(app.pushes.size() == 1 && app.pushes.front().first == std::vector<std::string>{"a", "b"}
        && app.pushes.front().second.at("payload") == Json::object({{"groupId", "led"}, {"invitedUserId", "guest"},
            {"invitedUserName", "user-guest"}, {"invitedBy", "user-me"}}), "invitation notice differs");
    require(app.log->lines == std::vector<std::string>{
        "me|user-me|グループ招待|「user-guest」をグループ「Open」に招待しました",
        "me|user-me|ロール変更|「user-guest」のロールを「leader」に変更しました（グループ: Open）"}, "activity log differs");
}
}

int main() {
    return fixture::run([] {
        check();
        checkManagement();
    });
}
