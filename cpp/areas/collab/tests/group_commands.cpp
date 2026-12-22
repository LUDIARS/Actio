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
    } else if (query.sql.contains("json_agg(user_id)")) {
        result.append({R"(["me","b","a"])"});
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
}

int main() { return fixture::run(check); }
