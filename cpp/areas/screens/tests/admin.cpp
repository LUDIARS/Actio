// The screens under /admin over a stand-in API: who gets in, what they ask for, and what they show.
#include <cstdio>
#include <exception>
#include "../../platform/tests/harness.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;

struct Api {
    std::vector<std::string> asked;
    Json sent;
    // The one address that is refused.
    std::string refuses;
    bool vault = true;
};

Api* api = nullptr;

Json answer(const std::string& path) {
    const auto list = [](const char* name, Json one) { return Json::object({{name, Json::array({std::move(one)})}}); };
    if (path == "/api/auth/users/list") return Json::object({{"users", Json::array({
        Json::object({{"id", "me"}, {"name", "<b>管理人</b>"}, {"email", "me@example.test"}, {"role", "admin"}, {"groups", Json::array()}}),
        Json::object({{"id", "u/2"}, {"name", "Aki"}, {"email", "aki@example.test"}, {"role", "general"},
            {"groups", Json::array({Json::object({{"id", "g1"}, {"name", "開発"}, {"role", "member"}})})}})})}});
    if (path == "/api/teams") return Json::object({{"teams", Json::array({
        Json::object({{"id", "t/1"}, {"name", "本社"}}), Json::object({{"id", "t2"}, {"name", nullptr}})})}});
    if (path.starts_with("/api/teams/memberships/")) return list("memberships", Json::object({{"teamId", "t/1"}, {"role", "leader"}}));
    if (path == "/api/settings") return Json::object({{"settings", Json::object({{"app.name", "\"Actio\""}, {"session.refreshTokenDays", "30"},
        {"session.accessTokenMinutes", "60"}, {"other.key", "見せない"}})}});
    if (path == "/api/user-prefs") return Json::object({{"preferences", Json::object({{"notify.task.self_completion", "false"}})}});
    if (path == "/api/admin/activity-logs") return list("logs", Json::object({{"timestamp", "2026-12-31T15:00:05.000Z"}, {"userName", "Aki"},
        {"action", "作成"}, {"detail", "<i>行</i>"}}));
    if (path == "/api/admin/db/tables") return Json::object({{"tables", Json::array({"tasks", "users"})}});
    if (path == "/api/admin/db/tables/tasks") return Json::object({{"columns", Json::array({"id", "note", "data"})}, {"totalRows", 120},
        {"rows", Json::array({Json::object({{"data", Json::object({{"a", 1}})}, {"note", nullptr}, {"id", "<t>"}}),
                              Json::object({{"id", std::string(150, 'x') + std::string(400, 'y')}, {"note", "あ"}, {"data", true}})})}});
    if (path == "/api/secrets/status") return Json::object({{"externalProviderEnabled", api->vault}});
    if (path == "/api/secrets/keys") return list("keys", Json::object({{"key", "JWT_SECRET"}, {"scope", "shared"}, {"hasValue", true}}));
    return Json::object({{"ok", true}});
}

void addApi(actio::Area& area) {
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        api->asked.push_back(request.method + ' ' + request.target);
        if (!request.body.empty()) api->sent = Json::parse(request.body);
        if (!api->refuses.empty() && request.target.starts_with(api->refuses)) return portus::json(Json::object({{"error", "断り <x>"}}), 409);
        return portus::json(answer(request.path));
    });
    // These areas are not part of the test, so their addresses need a row to match.
    for (const char* path : {"/api/auth/users/list", "/api/settings", "/api/user-prefs", "/api/admin/activity-logs", "/api/admin/db/tables",
             "/api/admin/db/tables/{name}", "/api/secrets/status", "/api/secrets/keys"})
        area.route("GET", path, actio::Guard::open(), [](actio::HttpCall&) { return portus::Reply(500); });
    for (const auto& [method, path] : std::vector<std::pair<const char*, const char*>>{{"PUT", "/api/settings"}, {"PUT", "/api/user-prefs"},
             {"POST", "/api/groups"}, {"POST", "/api/secrets/refresh"}})
        area.route(method, path, actio::Guard::open(), [](actio::HttpCall&) { return portus::Reply(500); });
}

Client client(std::string role) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"me", "管理人", "", std::move(role), actio::Access::Token};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {}, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

Request form(std::string target, std::string body) {
    return {.method = "POST", .target = std::move(target), .body = std::move(body), .headers = {{"Sec-Fetch-Site", "same-origin"}}};
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
using Asked = std::vector<std::string>;

void keepsOthersOut() {
    for (const char* role : {"general", "group_leader"}) {
        const auto screens = client(role);
        for (const char* path : {"/admin/settings", "/admin/settings?group=new", "/admin/activity-logs", "/admin/db?table=tasks", "/admin/secrets"}) {
            *api = {};
            const auto page = screens.get(path);
            require(page.status == 403 && has(page, "管理者権限が必要です") && api->asked.empty(), "a screen opened for someone who is no administrator");
            require(!has(page, "<button class=\"primary\"") && !has(page, "JWT_SECRET") && !has(page, "db-table"), "a refusal shows controls or data");
        }
        for (const char* path : {"/admin/settings", "/admin/settings/groups", "/admin/settings/notify", "/admin/secrets/refresh", "/admin/users/x/teams"}) {
            *api = {};
            require(screens.send(form(path, "name=a&team=t&member=1")).status == 403 && api->asked.empty(), "a form of an administrator was accepted");
        }
        *api = {};
        const auto users = screens.get("/admin/users?teams=u%2F2");
        require(users.status == 200 && api->asked == Asked{"GET /api/auth/users/list"}, "the user list asked for more than it may show");
        require(has(users, "同じグループ") && !has(users, "所属組織") && has(users, "aki@example.test"), "the user list offers an administrator's work");
    }
}

void showsPeople(const Client& screens) {
    *api = {};
    const auto page = screens.get("/admin/users");
    require(has(page, "&lt;b&gt;管理人&lt;/b&gt; <span class=\"users-me\">") && has(page, "未所属") && has(page, "<p class=\"note\">2件</p>"), "the list differs");
    require(!has(page, "name=\"role\"") && api->asked == Asked{"GET /api/auth/users/list"}, "a role can be changed");
    const auto found = screens.get("/admin/users?q=AKI&group=g1");
    require(has(found, "<p class=\"note\">1件</p>") && has(found, "value=\"g1\" selected") && has(found, "group=g1&amp;teams=u%2F2"), "a filter was lost");
    require(has(screens.get("/admin/users?q=none"), "該当するユーザーが見つかりません"), "an empty result says nothing");

    *api = {};
    const auto editor = screens.get("/admin/users?teams=u%2F2");
    require(api->asked == Asked{"GET /api/auth/users/list", "GET /api/teams", "GET /api/teams/memberships/u%2F2"}, "the editor asked for something else");
    require(has(editor, "Aki の所属組織") && has(editor, "value=\"1\" data-auto checked> 本社") && has(editor, "data-auto > t2"), "the teams differ");
    require(has(editor, "action=\"/admin/users/u%2F2/teams\""), "an id is not encoded in an address");

    *api = {};
    const auto joined = screens.send(form("/admin/users/u%2F2/teams", "team=t%2F1&member=1&return=%2Fadmin%2Fusers%3Fq%3Da"));
    require(header(joined, "location") == "/admin/users?q=a&teams=u%2F2" && api->asked == Asked{"PUT /api/teams/t%2F1/members/u%2F2"}
        && api->sent == Json::object({{"role", "member"}}), "joining asked for something else");
    *api = {};
    screens.send(form("/admin/users/u%2F2/teams", "team=t%2F1"));
    require(api->asked == Asked{"DELETE /api/teams/t%2F1/members/u%2F2"}, "leaving asked for something else");
    *api = {.asked = {}, .sent = {}, .refuses = "/api/teams/t2/members"};
    const auto refused = screens.send(form("/admin/users/u%2F2/teams", "team=t2&member=1"));
    require(refused.status == 409 && has(refused, "断り &lt;x&gt;") && has(refused, "Aki の所属組織"), "a refusal was lost");
}

void switchesModules(const Client& screens) {
    const auto page = screens.send({.target = "/admin/modules?category=other", .headers = {{"Cookie", "actio_hidden=%2Fadmin%2Fdb"}}});
    require(has(page, "class=\"chosen\" href=\"/admin/modules?category=other\"") && has(page, "一括無効化") && has(page, "badge red"), "the modules differ");
    require(has(screens.get("/admin/modules?category=%3Cx%3E"), "class=\"chosen\" href=\"/admin/modules?category=event\""), "an unknown category was taken");
    const auto cookie = [&](std::string body, std::string before) {
        auto request = form("/admin/modules", std::move(body));
        request.headers.emplace_back("Cookie", "actio_hidden=" + before);
        const auto reply = header(screens.send(request), "set-cookie");
        return reply.substr(0, reply.find(';'));
    };
    require(cookie("category=task&item=%2Fpm", "") == "actio_hidden=%2Fpm", "an entry was not hidden");
    require(cookie("category=task&item=%2Fpm", "%2Fpm%20%2Ftasks") == "actio_hidden=%2Ftasks", "an entry was not shown");
    require(cookie("category=task&item=%2Fnowhere", "%2Fpm") == "actio_hidden=%2Fpm", "an unknown entry was hidden");
    require(cookie("category=task&group=tasks", "%2Ftasks") == "actio_hidden=%2Ftasks%20%2Fui%2Ftasks%20%2Ftasks%2Fplanning", "a group was not hidden");
    require(cookie("category=task&group=tasks", "%2Ftasks%20%2Fpm%20%2Fui%2Ftasks%20%2Ftasks%2Fplanning") == "actio_hidden=%2Fpm", "a group was not shown");
    const auto reader = client("general");
    require(reader.send(form("/admin/modules", "item=%2Fpm")).status == 403, "a reader switched a module");
    const auto shown = reader.get("/admin/modules");
    require(has(shown, "閲覧のみ可能です") && !has(shown, "action=\"/admin/modules\""), "a reader is offered a switch");
}

void savesSettings(const Client& screens) {
    *api = {};
    const auto page = screens.get("/admin/settings?notice=saved");
    require(api->asked == Asked{"GET /api/settings", "GET /api/user-prefs"}, "the settings asked for something else");
    require(has(page, "value=\"&quot;Actio&quot;\"") && has(page, "value=\"30\" min=\"1\" max=\"365\"") && !has(page, "見せない"), "the settings differ");
    require(has(page, "設定を保存しました") && has(page, "name=\"on\" value=\"1\" data-auto >") && has(page, "href=\"/api/settings/export\" download"), "a part is missing");
    *api = {};
    const std::string typed = "app.name=%3CA%3E&session.refreshTokenDays=7&session.accessTokenMinutes=15&role=admin";
    require(header(screens.send(form("/admin/settings", typed)), "location") == "/admin/settings?notice=saved", "saving did not lead back");
    require(api->sent == Json::object({{"settings", Json::object({{"app.name", "<A>"}, {"session.refreshTokenDays", "7"}, {"session.accessTokenMinutes", "15"}})}}),
            "the API received something else");
    *api = {.asked = {}, .sent = {}, .refuses = "/api/settings"};
    const auto refused = screens.send(form("/admin/settings", typed));
    require(refused.status == 409 && has(refused, "value=\"&lt;A&gt;\"") && has(refused, "value=\"7\""), "a refusal lost what was typed");

    *api = {};
    require(header(screens.send(form("/admin/settings/groups", "name=+%E7%B5%84+&description=+")), "location") == "/admin/settings?notice=group"
        && api->sent == Json::object({{"name", "組"}}), "a group was not created");
    *api = {.asked = {}, .sent = {}, .refuses = "/api/groups"};
    require(has(screens.send(form("/admin/settings/groups", "name=a&description=kept")), "value=\"kept\""), "a refused group lost its text");
    *api = {};
    require(has(screens.send(form("/admin/settings/groups", "name=+")), "グループ名は必須です") && api->asked.front().starts_with("GET"), "an empty name reached the API");
    *api = {};
    screens.send(form("/admin/settings/notify", ""));
    require(api->asked == Asked{"PUT /api/user-prefs"} && api->sent == Json::object({{"preferences", Json::object({{"notify.task.self_completion", "false"}})}}),
            "the notification choice differs");
}

void showsRecords(const Client& screens) {
    *api = {};
    const auto logs = screens.get("/admin/activity-logs");
    require(has(logs, "2027/01/01 00:00:05") && has(logs, "&lt;i&gt;行&lt;/i&gt;") && api->asked == Asked{"GET /api/admin/activity-logs?limit=50"}, "the log differs");

    *api = {};
    require(!has(screens.get("/admin/db"), "db-table\"") && api->asked == Asked{"GET /api/admin/db/tables"}, "a table was read unasked");
    *api = {};
    const auto page = screens.get("/admin/db?table=tasks&offset=70");
    require(api->asked == Asked{"GET /api/admin/db/tables", "GET /api/admin/db/tables/tasks?limit=50&offset=50"}, "the table was read differently");
    require(has(page, "&lt;t&gt;") && has(page, ">NULL<") && has(page, "{&quot;a&quot;:1}") && has(page, ">true<"), "a cell differs");
    require(has(page, "<th>id</th><th>note</th><th>data</th>") && has(page, "2 / 3") && has(page, "offset=100"), "the columns or pages differ");
    require(has(page, ">" + std::string(150, 'x') + std::string(50, 'y') + "…<"), "a long value was not shortened");
    require(has(screens.get("/admin/db?table=tasks&offset=-9x"), "<button type=\"button\" disabled>前へ"), "a broken offset was taken");
    *api = {.asked = {}, .sent = {}, .refuses = "/api/admin/db/tables/x%2Fy"};
    const auto refused = screens.get("/admin/db?table=x%2Fy");
    require(refused.status == 409 && has(refused, "断り") && has(refused, ">users</a>"), "a refused table was lost");
}

void namesSecretsOnly(const Client& screens) {
    *api = {};
    const auto page = screens.get("/admin/secrets");
    require(has(page, "<td>JWT_SECRET</td><td>shared</td><td>設定済み</td>")
        && api->asked == Asked{"GET /api/secrets/status", "GET /api/secrets/keys"}, "the secrets differ");
    *api = {};
    require(header(screens.send(form("/admin/secrets/refresh", "")), "location") == "/admin/secrets"
        && api->asked == Asked{"POST /api/secrets/refresh"}, "a refresh asked for something else");
    *api = {.asked = {}, .sent = {}, .refuses = "/api/secrets/refresh"};
    const auto refused = screens.send(form("/admin/secrets/refresh", ""));
    require(has(refused, "シークレットの再取得に失敗しました") && !has(refused, "断り"), "a refresh failure shows the server's words");
    *api = {.asked = {}, .sent = {}, .refuses = {}, .vault = false};
    require(has(screens.get("/admin/secrets"), "設定されていません") && api->asked.size() == 1, "keys were read without a vault");
}
}

int main() try {
    Api state;
    api = &state;
    const auto screens = client("admin");
    keepsOthersOut();
    showsPeople(screens);
    switchesModules(screens);
    savesSettings(screens);
    showsRecords(screens);
    namesSecretsOnly(screens);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
