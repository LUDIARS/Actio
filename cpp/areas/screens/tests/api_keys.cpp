// Domain: web-frontend
// /api-keys shows a new secret in one answer only.
#include "stand_in.hpp"

namespace {
using namespace screen_test;

const std::string secret(64, 'f');

void answer() {
    api = {};
    api.answers["GET /api/external/clients"] = {200, Json::object({{"clients", Json::array({
        Json::object({{"id", "a/1"}, {"clientId", "scl_1"}, {"name", "<b>鍵</b>"}, {"scopes", Json::array({"calendar", "tasks"})}, {"isActive", true},
                      {"createdAt", "2026-12-03T15:00:00.000Z"}, {"lastUsedAt", nullptr}}),
        Json::object({{"id", "b"}, {"clientId", "scl_2"}, {"name", "止めた鍵"}, {"scopes", Json::array()}, {"isActive", false},
                      {"createdAt", "2026-01-02T00:00:00.000Z"}, {"lastUsedAt", "2026-12-20T00:00:00.000Z"}})})}})};
    const auto issued = Json::object({{"client", Json::object({{"name", "<b>新</b>"}, {"clientId", "scl_new"}, {"clientSecret", secret}})}});
    api.answers["POST /api/external/clients"] = {201, issued};
    api.answers["POST /api/external/clients/a%2F1/regenerate"] = {200, issued};
    api.answers["GET /api/external/docs"] = {200, Json::object({{"title", "見出し"}, {"modules", Json::object({{"calendar", Json::object({{"basePath", "/api/x"},
        {"endpoints", Json::array({Json::object({{"method", "GET"}, {"path", "/<id>"}, {"description", "一覧"}})})}})}})}})};
}

void lists(const Client& screens) {
    answer();
    const auto page = open(screens, "/api-keys");
    require(page.status == 200 && has(page, "&lt;b&gt;鍵&lt;/b&gt;") && !has(page, "<b>鍵") && has(page, "スコープ: カレンダー, tasks"), "the keys are wrong");
    require(has(page, "作成日: 2026/12/4<") && has(page, "作成日: 2026/1/2 | 最終使用: 2026/12/20"), "a date is not in Japan time");
    require(has(page, "action=\"/api-keys/a%2F1/active\"") && has(page, "value=\"0\">無効化") && has(page, "value=\"1\">有効化") && has(page, "(無効)"), "a key cannot be switched");
    require(api.asked == std::vector<std::string>{"GET /api/external/clients"}, "the list asked for more");
}

void issues(const Client& screens) {
    answer();
    const auto form = open(screens, "/api-keys?new=1&docs=1", "keys-new keys-form");
    require(has(form, "name=\"scope-calendar\" value=\"1\" checked>") && has(form, "name=\"scope-scrum-master\" value=\"1\" >") && api.asked.empty(), "the form is wrong");
    for (const auto& [target, body] : {std::pair("/api-keys", "name=+App+&scope-calendar=1&scope-scrum-master=1"), std::pair("/api-keys/a%2F1/regenerate", "")}) {
        const auto made = submit(screens, target, body);
        require(made.status == 200 && has(made, secret) && has(made, "&lt;b&gt;新&lt;/b&gt;") && has(made, "data-once"), "the secret was not shown");
        // Nothing but this one body may carry it.
        require(header(made, "cache-control") == "no-store", "the secret may be cached");
        for (const auto& [name, value] : made.headers) require(!value.contains(secret) && portus::to_lower(name) != "set-cookie", "the secret left the page");
        require(has(made, "data-screen=\"/api-keys\"") && !has(open(screens, "/api-keys"), secret), "the secret stayed");
    }
    submit(screens, "/api-keys", "name=+App+&scope-calendar=1&scope-scrum-master=1");
    require(api.sent == Json::object({{"name", "App"}, {"scopes", Json::array({"calendar", "scrum-master"})}}), "the key was asked for differently");
}

void refuses(const Client& screens) {
    answer();
    const auto unnamed = submit(screens, "/api-keys", "name=+&scope-calendar=1"), unscoped = submit(screens, "/api-keys", "name=%3Ci%3E");
    require(unnamed.status == 400 && has(unnamed, "名前を入力してください") && unscoped.status == 400 && has(unscoped, "スコープを1つ以上") && has(unscoped, "value=\"&lt;i&gt;\"")
        && !asked("POST /api/external/clients"), "a useless key was made");
    api.answers["DELETE /api/external/clients/b"] = {404, Json::object({{"error", "API client not found"}})};
    const auto missing = submit(screens, "/api-keys/b/delete");
    require(missing.status == 404 && has(missing, "API client not found"), "another person's key was not refused");
    api.asked.clear();
    for (const char* target : {"/api-keys", "/api-keys/b/delete", "/api-keys/b/active", "/api-keys/a%2F1/regenerate"})
        require(submit(screens, target, "name=x&scope-calendar=1", "cross-site").status == 403 && api.asked.empty(), "another site's form was accepted");
    require(header(open(client("general", actio::Access::Anonymous), "/api-keys"), "location") == "/login" && api.asked.empty(), "a stranger saw the keys");
}

void changes(const Client& screens) {
    answer();
    require(header(submit(screens, "/api-keys/b/active", "active=1"), "location") == "/api-keys" && asked("PUT /api/external/clients/b")
        && api.sent == Json::object({{"isActive", true}}), "a key was not switched on");
    submit(screens, "/api-keys/b/active", "active=0");
    require(api.sent == Json::object({{"isActive", false}}), "a key was not switched off");
    require(submit(screens, "/api-keys/a%2F1/delete").status == 303 && asked("DELETE /api/external/clients/a%2F1"), "a key was not deleted");
}

void documents(const Client& screens) {
    answer();
    const auto page = open(screens, "/api-keys?docs=1", "keys-docs-toggle keys-docs");
    require(has(page, "ドキュメントを閉じる") && has(page, "カレンダー — /api/x") && has(page, "/&lt;id&gt;") && has(page, "verb-get") && api.asked == std::vector<std::string>{"GET /api/external/docs"},
        "the reference is wrong");
}
}

int main() {
    return run([] {
        const auto screens = client();
        lists(screens);
        issues(screens);
        refuses(screens);
        changes(screens);
        documents(screens);
    });
}
