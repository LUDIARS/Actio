// Domain: web-frontend
// The notification screen over a stand-in API: its three tabs, the secret that is shown once, and who may send its forms.
#include <algorithm>
#include <cstdio>
#include <exception>
#include <map>
#include "../../platform/tests/harness.hpp"
#include "../screen.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;

struct Api {
    std::map<std::string, std::pair<int, std::string>> refused;
    std::vector<std::string> asked;
    Json sent;
};
Api api;

portus::Reply answer(const portus::RequestContext& request) {
    const auto what = request.method + ' ' + request.path;
    if (const auto found = api.refused.find(what); found != api.refused.end())
        return portus::json(Json::object({{"error", found->second.second}}), found->second.first);
    const auto words = Json::parse(R"({"id":"t/1","event":"custom.<event>","platform":"teams","title":"{title} <b>","body":"\n1 行目","useCodeBlock":true,"codeBlockLang":"json","isDefault":false})");
    if (what == "GET /api/m5/notifications/history")
        return portus::json(Json::parse(R"({"notifications":[{"id":"n/1","event":"sync.conflict","title":"<b>競合</b>","body":"<i>本文</i>","isRead":false,"createdAt":"2027-01-05T00:03:07.000Z"},
            {"id":"n2","event":"other","title":"済み","body":"","isRead":true,"createdAt":"2026-12-31T15:00:00.000Z"}]})"));
    if (what == "GET /api/m5/webhooks")
        return portus::json(Json::parse(R"({"webhooks":[{"id":"w/1","url":"https://a.test/<x>","events":["schedule.changed","custom"],"isActive":true,"failCount":2,"lastDeliveredAt":null}]})"));
    if (what == "GET /api/m5/templates") {
        auto fixed = words;
        fixed.set("id", "t2");
        fixed.set("isDefault", true);
        return portus::json(Json::object({{"templates", Json::array({words, fixed})}}));
    }
    if (what == "GET /api/m5/templates/t%2F1") return portus::json(Json::object({{"template", words}}));
    return portus::json(Json::object({{"secret", "秘密<1>"}}));
}

void addApi(actio::Area& area) {
    for (const auto& [method, path] : std::initializer_list<std::pair<const char*, const char*>>{{"GET", "/api/m5/notifications/history"},
             {"POST", "/api/m5/notifications/{id}/read"}, {"DELETE", "/api/m5/notifications/{id}"}, {"GET", "/api/m5/templates"}, {"GET", "/api/m5/templates/{id}"},
             {"POST", "/api/m5/templates"}, {"PUT", "/api/m5/templates/{id}"}, {"DELETE", "/api/m5/templates/{id}"}, {"GET", "/api/m5/webhooks"},
             {"POST", "/api/m5/webhooks"}, {"DELETE", "/api/m5/webhooks/{id}"}, {"POST", "/api/m5/webhooks/{id}/rotate-secret"}})
        area.route(method, path, actio::Guard::open(), [](actio::HttpCall& call) {
            api.asked.push_back(call.request.method + ' ' + call.request.target);
            if (!call.request.body.empty()) api.sent = Json::parse(call.request.body);
            return answer(call.request);
        });
}

Client client(actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "Local user", "", "general", access};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

portus::Reply submit(const Client& screens, std::string target, std::string body = {}, std::string site = "same-origin") {
    return screens.send({.method = "POST", .target = std::move(target), .body = std::move(body), .headers = {{"Sec-Fetch-Site", std::move(site)}}});
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
using Asked = std::vector<std::string>;

void showsTheHistory(const Client& screens) {
    api = {};
    const auto page = screens.get("/notifications?notice=notice-deleted");
    require(has(page, "&lt;b&gt;競合&lt;/b&gt;") && has(page, "&lt;i&gt;本文&lt;/i&gt;") && has(page, "予定競合") && has(page, ">other<"), "a notice became markup or lost its event");
    require(has(page, "2027/1/5 9:03:07") && has(page, "2027/1/1 0:00:00"), "a time is not in Japan time");
    require(has(page, "/notifications/n%2F1/read\"") && !has(page, "/notifications/n2/read\"") && has(page, "/notifications/n2/delete\""), "a read notice can be read again");
    require(has(page, "role=\"status\">通知を削除しました") && !has(screens.get("/notifications?notice=%3Cb%3E"), "role=\"status\">&lt;"), "an address put its own words on the page");
    require(has(page, "popovertarget=\"help-window\"") && has(page, "通知の設定方法"), "the page lost its help");
    require(api.asked.front() == "GET /api/m5/notifications/history", "the history asked for something else");
    api = {};
    submit(screens, "/notifications/n%2F1/read");
    require(header(submit(screens, "/notifications/n%2F1/delete"), "location") == "/notifications?notice=notice-deleted", "a removal did not lead back");
    require(api.asked == Asked{"POST /api/m5/notifications/n%2F1/read", "DELETE /api/m5/notifications/n%2F1"}, "a notice asked for something else");
}

void showsASecretOnce(const Client& screens) {
    api = {};
    const auto list = screens.get("/notifications?tab=webhooks");
    require(has(list, "https://a.test/&lt;x&gt;") && has(list, "授業予定変更") && has(list, ">custom<") && has(list, "<td>2</td>") && !has(list, "再表示されません"), "the endpoints are wrong");
    require(!has(list, "/test\"") && !has(list, ">Test<"), "a button that always fails came back");
    api = {};
    const auto made = submit(screens, "/notifications/webhooks", "url=https%3A%2F%2Fb.test%2F%3Fa%3D1%26b&event%3Async.conflict=1&event%3Aschedule.confirmed=1&event%3Aunknown=1");
    require(made.status == 200 && has(made, "秘密&lt;1&gt;") && header(made, "cache-control") == "no-store" && header(made, "location").empty(), "the secret is not in the answer");
    require(has(made, "data-screen=\"/notifications?tab=webhooks\"") && header(made, "set-cookie").empty(), "the secret left the answer");
    require(api.asked.front() == "POST /api/m5/webhooks" && api.sent == Json::object({{"url", "https://b.test/?a=1&b"},
        {"events", Json::array({"schedule.confirmed", "sync.conflict"})}}), "the API received another endpoint");
    require(!has(screens.get("/notifications?tab=webhooks"), "秘密"), "the secret stayed");
    api = {};
    require(has(submit(screens, "/notifications/webhooks/w%2F1/rotate"), "秘密&lt;1&gt;") && api.asked.front() == "POST /api/m5/webhooks/w%2F1/rotate-secret", "a rotation shows no secret");
    require(header(submit(screens, "/notifications/webhooks/w%2F1/delete"), "location") == "/notifications?tab=webhooks&notice=webhook-deleted", "a removal did not lead back");

    api = {.refused = {{"POST /api/m5/webhooks", {400, "断り"}}, {"POST /api/m5/webhooks/w9/rotate-secret", {403, "Forbidden"}}}};
    const auto refused = submit(screens, "/notifications/webhooks", "url=x%22&event%3Async.conflict=1");
    require(refused.status == 400 && has(refused, "Error: 断り") && has(refused, "value=\"x&quot;\"") && has(refused, "name=\"event:sync.conflict\" value=\"1\" checked>") && !has(refused, "秘密"),
            "a refusal lost what was typed");
    const auto others = submit(screens, "/notifications/webhooks/w9/rotate");
    require(others.status == 403 && has(others, "Error: Forbidden") && !has(others, "再表示されません"), "another person's endpoint gave a secret");
    api = {};
    require(submit(screens, "/notifications/webhooks", "url=").status == 400 && api.asked.front().starts_with("GET"), "an empty address reached the API");
}

void savesTemplates(const Client& screens) {
    api = {};
    const auto list = screens.get("/notifications?tab=templates");
    require(has(list, "custom.&lt;event&gt;") && has(list, "{title} &lt;b&gt;") && has(list, "/templates/t%2F1/delete\"") && !has(list, "/templates/t2/delete\""), "the templates are wrong");
    const auto edit = screens.get("/notifications?tab=templates&edit=t%2F1");
    require(has(edit, "テンプレート編集") && has(edit, "rows=\"4\"") && has(edit, "required>\n\n1 行目</textarea>"), "the form lost a leading line break");
    require(has(edit, "<option value=\"custom.&lt;event&gt;\" selected>") && has(edit, "<option value=\"teams\" selected>"), "an unknown event would be lost by saving");
    api = {};
    const auto saved = submit(screens, "/notifications/templates/t%2F1", "event=sync.conflict&platform=all&title=a&body=b&codeBlockLang=");
    require(header(saved, "location") == "/notifications?tab=templates&notice=template-updated" && api.asked == Asked{"PUT /api/m5/templates/t%2F1"}
        && api.sent == Json::object({{"event", "sync.conflict"}, {"platform", "all"}, {"title", "a"}, {"body", "b"}, {"useCodeBlock", false}, {"codeBlockLang", nullptr}}),
        "the API received another template");
    require(header(submit(screens, "/notifications/templates", "event=*&platform=line&title=a&body=b&useCodeBlock=1&codeBlockLang=json"), "location")
        == "/notifications?tab=templates&notice=template-created" && api.sent.at("codeBlockLang") == Json("json"), "a new template was not saved");
    api = {};
    const auto incomplete = submit(screens, "/notifications/templates", "event=sync.conflict&title=&body=%3C%2Ftextarea%3E&platform=line");
    require(incomplete.status == 400 && has(incomplete, "&lt;/textarea&gt;</textarea>") && has(incomplete, "<option value=\"line\" selected>")
        && std::ranges::none_of(api.asked, [](const auto& one) { return one.starts_with("POST"); }), "an incomplete template lost what was typed or reached the API");
    api = {.refused = {{"DELETE /api/m5/templates/t2", {400, "Cannot delete default template"}}}};
    require(has(submit(screens, "/notifications/templates/t2/delete"), "Error: Cannot delete default template"), "a refusal was silent");
}

void readsOnlyWhatIsAsked(const Client& screens) {
    const auto part = [&](std::string target, std::string parts) {
        api = {};
        screens.send({.target = std::move(target), .headers = {{"X-Actio-Parts", std::move(parts)}}});
        return api.asked;
    };
    require(part("/notifications?tab=webhooks&open=new", "webhook-form").empty(), "opening a form read the list");
    require(part("/notifications?tab=webhooks", "webhook-secret").empty(), "closing the secret read the list");
    require(part("/notifications?tab=templates", "notifications-message notifications-tabs notifications-tab") == Asked{"GET /api/m5/templates"}, "a tab read another tab");
}

void refusesStrangers(const Client& screens) {
    for (const char* target : {"/notifications/a/read", "/notifications/a/delete", "/notifications/webhooks", "/notifications/webhooks/a/rotate",
             "/notifications/webhooks/a/delete", "/notifications/templates", "/notifications/templates/a", "/notifications/templates/a/delete"}) {
        api = {};
        require(submit(screens, target, "url=a&event=a&title=a&body=a", "cross-site").status == 403 && api.asked.empty(), "another site's form was accepted");
        require(header(submit(client(actio::Access::Anonymous), target), "location") == "/login" && api.asked.empty(), "a stranger changed something");
    }
}
}

int main() try {
    const auto screens = client();
    showsTheHistory(screens);
    showsASecretOnce(screens);
    savesTemplates(screens);
    readsOnlyWhatIsAsked(screens);
    refusesStrangers(screens);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
