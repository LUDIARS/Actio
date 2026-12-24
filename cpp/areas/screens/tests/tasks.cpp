// Domain: web-frontend
// The task screen over a stand-in API: what it asks for, what it shows, and who may send its forms.
#include <cstdio>
#include <exception>
#include "../../platform/tests/harness.hpp"
#include "../screen.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;
using actio::Guard;
using actio::HttpCall;

struct Api {
    std::vector<std::string> asked;
    Json sent;
    int status = 200;
};

Api* api = nullptr;

void addApi(actio::Area& area) {
    const auto task = Json::object({{"id", "a/1"}, {"title", "<b>題名</b>"}, {"status", "open"}, {"priority", "high"}, {"kind", "task"},
        {"deadline", "2026-12-31T09:00:00.000Z"}, {"category", "開発, 要整理"}, {"description", "\n先頭の改行"}});
    // These addresses belong to the older table, so the stand-in answers in front of it.
    area.middleware(900, [task](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        api->asked.push_back(request.method + ' ' + request.target);
        if (!request.body.empty()) api->sent = Json::parse(request.body);
        if (api->status != 200) return portus::json(Json::object({{"error", "断りの <理由>"}}), api->status);
        if (request.path == "/api/tasks/categories") return portus::json(Json::object({{"items", Json::array({"開発"})}}));
        if (request.path == "/api/tasks" && request.method == "GET")
            return portus::json(Json::object({{"tasks", Json::array({task})}, {"nextCursor", "次"}}));
        return portus::json(Json::object({{"task", task}}));
    });
}

Client client(actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "Local user", "", "general", access};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

Request form(std::string target, std::string body, std::string site = "same-origin") {
    return {.method = "POST", .target = std::move(target), .body = std::move(body), .headers = {{"Sec-Fetch-Site", std::move(site)}}};
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }

void showsTheList(const Client& screens) {
    *api = {};
    const auto page = screens.get("/tasks?status=open&q=a%26b&kind=all&notice=%3Cb%3E");
    require(page.status == 200 && header(page, "cache-control") == "no-store", "the list did not open");
    require(has(page, "&lt;b&gt;題名&lt;/b&gt;") && !has(page, "<b>題名"), "a title became markup");
    require(has(page, "期限: 12/31(木) 18:00"), "a deadline is not in Japan time");
    require(has(page, "<span class=\"untidy\">要整理</span>"), "a category lost its mark");
    require(has(page, "action=\"/tasks/a%2F1/status\""), "an id is not encoded in an address");
    require(!has(page, "role=\"status\">&lt;"), "an address put its own words on the page");
    require(has(page, "cursor=%E6%AC%A1"), "the next page has no address");
    require(api->asked == std::vector<std::string>{"GET /api/tasks/categories",
        "GET /api/tasks?status=open&q=a%26b&sort=personal&kind=all&scope=owned"}, "the list asked for something else");
    // Unknown words fall back instead of reaching the API.
    *api = {};
    screens.get("/tasks?kind=x&scope=%27&status=y");
    require(api->asked.back() == "GET /api/tasks?sort=personal&kind=task&scope=owned", "an unknown filter reached the API");
}

void buildsOnlyWhatIsAsked(const Client& screens) {
    *api = {};
    const auto part = screens.send({.target = "/tasks?new=1", .headers = {{"X-Actio-Parts", "tasks-head tasks-form"}}});
    require(has(part, "新規タスク") && api->asked == std::vector<std::string>{"GET /api/tasks/categories"}, "a part read the whole list");
    const auto edit = screens.get("/tasks?edit=a%2F1");
    require(has(edit, "タスクを編集") && has(edit, "rows=\"2\">\n\n先頭の改行</textarea>"), "the form lost a leading line break");
    require(has(edit, "value=\"2026-12-31T18:00\""), "the form is not in Japan time");
}

void savesForms(const Client& screens) {
    *api = {};
    const auto saved = screens.send(form("/tasks", "return=%2Ftasks%3Fkind%3Dall&title=+%E9%A1%8C+&status=open&kind=issue&priority=low"
        "&executorType=ai&aiExecutor=&deadline=2026-12-31T18%3A00&estimatedMinutes=30&publicHidden=1&description=a%0D%0Ab"));
    require(saved.status == 303 && header(saved, "location") == "/tasks?kind=all&notice=created", "a created task did not lead back");
    require(api->asked.front() == "POST /api/tasks" && api->sent == Json::object({{"title", "題"}, {"description", "a\r\nb"},
        {"requirements", nullptr}, {"status", "open"}, {"kind", "issue"}, {"publicHidden", true}, {"publicSummary", nullptr},
        {"category", nullptr}, {"priority", "low"}, {"deadline", "2026-12-31T18:00+09:00"}, {"estimatedMinutes", 30},
        {"executorType", "ai"}, {"aiExecutor", nullptr}}), "the API received something else");
    *api = {};
    require(header(screens.send(form("/tasks/a%2F1/status", "status=done&return=https%3A%2F%2Fother.test%2F")), "location") == "/tasks",
            "a form led to another site");
    require(api->asked == std::vector<std::string>{"PATCH /api/tasks/a%2F1"} && api->sent == Json::object({{"status", "done"}}), "a status change asked for something else");

    *api = {.asked = {}, .sent = {}, .status = 400};
    const auto refused = screens.send(form("/tasks", "title=%3Ci%3E&description=kept"));
    require(refused.status == 400 && has(refused, "Error: 断りの &lt;理由&gt;") && has(refused, "value=\"&lt;i&gt;\"") && has(refused, "\nkept</textarea>"),
            "a refusal lost what was typed");
    *api = {};
    require(has(screens.send(form("/tasks", "title=+")), "タイトルは必須です") && api->asked.front().starts_with("GET"), "an empty title reached the API");
}

void refusesStrangers(const Client& screens) {
    for (const char* site : {"cross-site", "same-site", "none"}) {
        *api = {};
        require(screens.send(form("/tasks/a/delete", "", site)).status == 403 && api->asked.empty(), "another site's form was accepted");
    }
    const auto old = [&](std::string origin) {
        return screens.send({.method = "POST", .target = "/tasks/a/delete", .headers = {{"Origin", std::move(origin)}}}).status;
    };
    require(old("http://127.0.0.1:17880") == 303 && old("http://127.0.0.1:1") == 403 && old("null") == 403, "the origin was not compared");
    *api = {};
    require(header(client(actio::Access::Anonymous).get("/tasks"), "location") == "/login" && api->asked.empty(), "a stranger saw the list");
}

void remembersTheMenu(const Client& screens) {
    const auto off = screens.send(form("/ui/menu", "item=%2Fpm&return=%2Ftasks"));
    require(header(off, "location") == "/tasks" && header(off, "set-cookie").starts_with("actio_hidden=%2Fpm;"), "a menu entry was not hidden");
    require(header(screens.send(form("/ui/menu", "item=%2Fnowhere&return=%2F%2Fother.test")), "location") == "/", "the menu led to another site");
    const auto page = screens.send({.target = "/tasks", .headers = {{"Cookie", "actio_hidden=%2Fpm; actio_theme=dark; actio_closed=menu-task"}}});
    require(has(page, "data-theme=\"dark\"") && has(page, "menu-group menu-hidden\" id=\"menu-m2-pm\"") && has(page, "id=\"menu-task\" data-remember >"),
            "a choice was forgotten");
}
}

int main() try {
    Api state;
    api = &state;
    const auto screens = client();
    showsTheList(screens);
    buildsOnlyWhatIsAsked(screens);
    savesForms(screens);
    refusesStrangers(screens);
    remembersTheMenu(screens);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
