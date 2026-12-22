// Groups over REST: which check answers first, the owner's protection, and what is logged.
#include "contracts/can_manage_group_contract.hpp"
#include "contracts/change_member_role_contract.hpp"
#include "contracts/require_modules_contract.hpp"
#include "tests/fixture.hpp"

namespace {
using fixture::Json;
using fixture::require;

// "led": me leader, boss owner, mate member. "joined": me member. "foreign": boss owner. "empty": nobody.
void answer(const portus::DbQuery& query, portus::DbResult& result) {
    const auto& p = query.params;
    const auto role = [&](std::string_view group, std::string_view user) -> const char* {
        if (group == "led") return user == "me" ? "leader" : user == "boss" ? "owner" : user == "mate" ? "member" : nullptr;
        if (group == "joined" && user == "me") return "member";
        return group == "foreign" && user == "boss" ? "owner" : nullptr;
    };
    if (query.sql.starts_with("SELECT name FROM groups")) {
        if (p.at(0) != "missing") result.append({p.at(0) == "led" ? "Led" : "Other"});
    } else if (query.sql.starts_with("SELECT role FROM group_members")) {
        if (const auto* found = role(*p.at(0), *p.at(1))) result.append({found});
    } else if (query.sql.starts_with("SELECT 1 FROM users")) {
        if (p.at(0) != "nobody") result.append({"1"});
    } else if (query.sql.starts_with("INSERT INTO group_members")) {
        if (!role(*p.at(1), *p.at(2))) result.append({p.at(0)});
    } else if (query.sql.starts_with("DELETE FROM group_members")) {
        if (role(*p.at(0), *p.at(1))) result.append({"m"});
    } else if (query.sql.starts_with("SELECT json_build_object('id', id, 'name', name")) {
        if (p.at(0) != "missing") result.append({R"({"id":"g","name":"G","description":null})"});
    }
}

void checkOrder() {
    fixture::App app;
    app.pool->answer = answer;
    const std::string base = "/api/groups/";
    // Detail: existence, then membership. Modules: membership, then existence.
    app.expect("GET", base + "missing", "", 404, "Group not found");
    app.expect("GET", base + "foreign", "", 403, "Not a member of this group");
    app.expect("GET", base + "missing/modules", "", 403, R"({"error":"Not a member"})");
    app.expect("GET", base + "led/modules", "", 200, R"({"enabledModules":[]})");
    // Invite and role: existence, permission, then body.
    app.expect("POST", base + "missing/invite", "{", 404, "Group not found");
    app.expect("POST", base + "joined/invite", "{", 403, "招待できます");
    app.expect("POST", base + "led/invite", "{", 400, "invalid_json");
    app.expect("POST", base + "led/invite", "{}", 400, "userId is required");
    app.expect("POST", base + "led/invite", R"({"userId":"nobody"})", 404, "User not found");
    app.expect("POST", base + "led/invite", R"({"userId":"mate"})", 409, "既にグループのメンバーです");
    app.expect("PUT", base + "missing/members/mate/role", "{", 404, "Group not found");
    app.expect("PUT", base + "joined/members/mate/role", "{", 403, "ロールを変更できます");
    app.expect("PUT", base + "led/members/nobody/role", R"({"role":"owner"})", 400, "role は leader/member");
    app.expect("PUT", base + "led/members/nobody/role", R"({"role":"leader"})", 404, "対象メンバー");
    app.expect("PUT", base + "led/members/boss/role", R"({"role":"member"})", 403, "オーナーのロール");
    // Update modules: permission, body, and Node's failure without looking at the group.
    app.expect("PUT", base + "missing/modules", "{", 403, "Permission denied");
    app.expect("PUT", base + "led/modules", R"({"enabledModules":"pm"})", 400, "must be an array");
    app.expect("PUT", base + "led/modules", R"({"enabledModules":["pm","x",1,null]})", 400, "Invalid module IDs: x, 1, ");
    app.expect("PUT", base + "led/modules", R"({"enabledModules":["pm"]})", 500, "Internal server error");
    app.expect("POST", "/api/groups", R"({"name":""})", 400, "name is required");
    app.expect("POST", "/api/groups", R"({"name":1})", 400, "name must be a string");
    app.expect("POST", base + "missing/join", "", 404, "Group not found");
    app.expect("POST", base + "led/join", "", 409, "Already a member");
    app.expect("POST", base + "foreign/leave", "", 404, "Not a member");
    require(app.log->lines.empty() && app.pool->commits == 0, "a refused request was committed or logged");

    app.identity->principal.role = "admin";
    app.expect("POST", base + "foreign/invite", R"({"userId":"mate"})", 200, "null をグループに招待しました");
    app.identity->principal = {};
    for (const char* path : {"my", "led", "led/modules", "users/search"})
        app.expect("GET", base + path, "", 401, "Authentication required");
}

void checkWrites() {
    fixture::App app;
    app.pool->answer = answer;
    app.expect("POST", "/api/groups", R"({"name":"New","description":""})", 201, "Group created");
    require(app.pool->writes.size() == 2 && app.pool->commits == 1, "the group and its owner are not one transaction");
    app.expect("POST", "/api/groups/foreign/join", "", 200, "Joined group");
    app.expect("POST", "/api/groups/led/leave", "", 200, "Left group");
    app.expect("POST", "/api/groups/led/invite", R"({"userId":"new"})", 200, "null をグループに招待しました");
    app.expect("PUT", "/api/groups/led/members/mate/role", R"({"role":"leader"})", 200, "ロールを leader に変更しました");
    require(app.log->lines == std::vector<std::string>{
        "me|Unknown|グループ作成|グループ「New」が追加されました",
        "me|Unknown|グループ参加|グループ「Other」に参加しました",
        "me|Unknown|グループ脱退|グループ「Led」から脱退しました",
        "me|Unknown|グループ招待|「null」をグループ「Led」に招待しました",
        "me|Unknown|ロール変更|「mate」のロールを「leader」に変更しました（グループ: Led）"}, "activity log differs");
}

void checkDetailFailures() {
    fixture::App app;
    app.pool->answer = [](const portus::DbQuery& query, portus::DbResult& result) {
        if (query.sql.contains("FROM group_events")) throw portus::DbRejected("statement failed", "42P01");
        answer(query, result);
    };
    app.expect("GET", "/api/groups/led", "", 200, R"("events":[])");
    app.pool->answer = [](const portus::DbQuery&, portus::DbResult&) { throw portus::DbRejected("statement failed", "42P01"); };
    app.expect("GET", "/api/groups/led", "", 500, "グループ情報の取得に失敗しました");
    app.pool->answer = [](const portus::DbQuery&, portus::DbResult&) { throw portus::DbTimeout("late"); };
    app.expect("GET", "/api/groups/led", "", 503, "Database unavailable");
}

// Lists longer than one chunk continue after the last row instead of stopping at the driver's cap.
void checkChunks() {
    fixture::App app;
    int calls = 0;
    app.pool->answer = [&](const portus::DbQuery& query, portus::DbResult& result) {
        ++calls;
        require((calls == 1) == (query.params.size() == 0), "wrong chunk bound");
        if (calls > 1) require(query.params.at(0) == "at" && query.params.at(1) == "id499", "wrong chunk start");
        for (int i = 0; i < (calls == 1 ? 500 : 2); ++i) result.append({R"({"id":"x"})", "at", "id" + std::to_string(i)});
    };
    const auto users = Json::parse(app.send("GET", "/api/groups/users/search").body);
    require(calls == 2 && users.at("users").items().size() == 502, "long list was cut");
}

void checkContracts() {
    using namespace actio::contracts;
    for (const auto* system : {"admin", "general"}) {
        for (const std::optional<std::string> member : {std::optional<std::string>{}, {"member"}, {"leader"}, {"owner"}})
            require(can_manage_group.post(actio::collab::canManageGroup(system, member), system, member), "C-140 rejects the code");
    }
    require(!can_manage_group.post(true, "general", std::optional<std::string>("member")), "C-140 accepts a member");
    fixture::App app;
    const auto connection = app.pool->acquire({});
    const actio::collab::Session db{*connection, {}};
    require(change_member_role.post("leader", db, "g", "u", Json("leader"))
        && !change_member_role.post("owner", db, "g", "u", Json("owner")), "C-141 differs");
    const auto input = Json::object({{"enabledModules", Json::array({"pm"})}});
    require(require_modules.post(actio::collab::requireModules(input), input)
        && !require_modules.post(Json::array({1}), input), "C-142 differs");
}
}

int main() {
    return fixture::run([] {
        checkOrder();
        checkWrites();
        checkDetailFailures();
        checkChunks();
        checkContracts();
    });
}
