// The door of the declared screens: who may use it, what it reads and does, and that one request acts once.
#include <filesystem>
#include <fstream>
#include <iterator>
#include "../front.hpp"
#include "stand_in.hpp"

namespace {
using namespace screen_test;
namespace front = actio::screens::front;

Json task(std::string id, Json more = Json::object()) {
    auto made = Json::object({{"id", std::move(id)}, {"ownerId", "actio-local"}, {"title", "題"}, {"status", "open"}, {"priority", "high"}, {"kind", "task"},
        {"category", "開発, 要整理"}, {"blockedBy", Json::array()}, {"description", "本文"}});
    for (const auto& [name, value] : more.members()) made.set(name, value);
    return made;
}

portus::Reply ask(const Client& screens, const char* verb, const Json& body, std::vector<std::pair<std::string, std::string>> headers = {{"Sec-Fetch-Site", "same-origin"}, {"Content-Type", "application/json"}}) {
    return screens.send({.method = "POST", .target = std::string("/ui/v1/") + verb, .body = body.dump(), .headers = std::move(headers)});
}
Json told(const Client& screens, const char* verb, const Json& body) { return Json::parse(ask(screens, verb, body).body); }
std::string connect(const Client& screens) { return told(screens, "connect", Json::object({{"contract", front::contract}})).at("session").as_string(); }
Json reading(const std::string& session, const char* op, Json input = Json::object(), Json known = Json::object()) {
    return Json::object({{"session", session}, {"reads", Json::array({Json::object({{"key", "a"}, {"op", op}, {"input", std::move(input)}})})}, {"known", std::move(known)}});
}
Json acting(const std::string& session, const char* request, const char* op, Json input) {
    return Json::object({{"session", session}, {"requestId", request}, {"op", op}, {"input", std::move(input)}});
}

void admitsOnlyItsOwnPages(const Client& screens) {
    api = {};
    const auto hello = Json::object({{"contract", front::contract}});
    for (const auto& headers : std::vector<std::vector<std::pair<std::string, std::string>>>{
             {{"Sec-Fetch-Site", "cross-site"}, {"Content-Type", "application/json"}}, {{"Sec-Fetch-Site", "none"}, {"Content-Type", "application/json"}},
             {{"Origin", "https://other.test"}, {"Content-Type", "application/json"}}, {{"Content-Type", "application/json"}},
             {{"Sec-Fetch-Site", "same-origin"}, {"Content-Type", "text/plain"}}, {{"Sec-Fetch-Site", "same-origin"}}})
        for (const char* verb : {"connect", "sync", "act", "close"}) require(ask(screens, verb, hello, headers).status == 403, "another site reached the door");
    require(ask(client("general", actio::Access::Anonymous), "connect", hello).status == 401, "a stranger connected");
    require(ask(screens, "connect", Json::object({{"contract", "actio-front/0"}})).status == 409, "another contract connected");
    const auto opened = told(screens, "connect", hello);
    require(opened.at("humans") == Json::array({"tasks.delete"}) && opened.at("writes") == Json::array({"tasks.create", "tasks.edit"}), "a level is wrong");
    require(told(screens, "close", Json::object({{"session", opened.at("session")}})).at("closed").as_bool(), "a page could not leave");
    require(told(screens, "sync", reading(opened.at("session").as_string(), "tasks.list")).at("error") == Json("not_connected"), "a closed connection still reads");
    // A session is no proof of who somebody is.
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"one", "", "", "general", actio::Access::Token};
    made->identity = identity;
    const Client shared(actio::assembleApp("test", made, {}, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
    const auto session = connect(shared);
    identity->principal.id = "two";
    require(ask(shared, "sync", reading(session, "tasks.list")).status == 409 && api.asked.empty(), "a session worked for another person");
}

void readsWhatChanged(const Client& screens) {
    api = {};
    const auto soon = portus::iso_time(portus::now_ms() - 1000);
    api.answers["GET /api/tasks"] = {200, Json::object({{"tasks", Json::array({
        task("a/1", Json::object({{"deadline", soon}, {"blockedBy", Json::array({"b", "x"})}, {"pluginPayload", Json::object({{"pull_requests", Json::array({
            Json::object({{"provider", "github"}, {"repository", "r"}, {"number", 3}, {"id", "p"}, {"url", "javascript:1"}, {"review", "approved"}}), Json("x")})}})}})),
        task("b", Json::object({{"deadline", soon}, {"status", "done"}, {"ownerId", "other"}, {"sprintId", "s"}, {"assigneeId", "ai:codex"}}))})}, {"nextCursor", "次"}})};
    const auto session = connect(screens);
    const auto first = told(screens, "sync", reading(session, "tasks.list", Json::object({{"status", "active"}, {"q", "a&b"}, {"size", "100"}}))).at("results").items().front();
    require(api.asked == std::vector<std::string>{"GET /api/tasks?q=a%26b&status=open%2Cin_progress%2Cblocked&kind=task&scope=owned&sort=personal&limit=100"}, "the list asked for something else");
    const auto& rows = first.at("data").at("tasks").items();
    require(first.at("state") == Json("changed") && first.at("data").at("more").as_bool() && rows.size() == 2, "the list is wrong");
    require(rows[0].at("due") == Json("late") && rows[1].at("due") == Json("closed"), "lateness is wrong");
    require(rows[0].at("waitsFor") == Json::array({"題", "一覧外のタスク"}) && rows[0].at("categories") == Json::array({"開発", "要整理"}), "a row lost a fact");
    const auto& request = rows[0].at("pullRequests").items();
    require(request.size() == 1 && request[0].at("url").is_null() && request[0].at("review") == Json("stale"), "a pull request is wrong");
    require(rows[0].at("canDelete").as_bool() && !rows[1].at("canDelete").as_bool() && !rows[1].at("canEdit").as_bool() && rows[1].at("aiOwner") == Json("codex"), "a right is wrong");
    require(!rows[0].find("description") && !rows[0].find("ownerId"), "a list carries what no screen needs");
    const auto again = told(screens, "sync", reading(session, "tasks.list", Json::object(), Json::object({{"a", first.at("mark")}}))).at("results").items().front();
    require(again.at("state") == Json("same") && !again.find("data"), "an unchanged answer was sent again");

    api.answers["GET /api/tasks/a%2F1"] = {404, Json::object({{"error", "Task not found"}})};
    const auto missing = told(screens, "sync", reading(session, "tasks.show", Json::object({{"id", "a/1"}}))).at("results").items().front();
    require(missing.at("state") == Json("failed") && missing.at("error") == Json("not_found"), "a missing task looks found");
}

void refusesWhatIsNotListed(const Client& screens) {
    api = {};
    const auto session = connect(screens);
    const auto input = [](std::initializer_list<Json::Member> members) { return Json::object(members); };
    for (const auto& wrong : {reading(session, "tasks.list", input({{"kind", "x"}})), reading(session, "tasks.list", input({{"size", "201"}})),
                             reading(session, "tasks.list", input({{"size", 50}})), reading(session, "tasks.list", input({{"team_id", "x"}})),
                             reading(session, "tasks.show"), reading(session, "tasks.show", input({{"id", nullptr}})), reading(session, "tasks.show", input({{"id", " "}}))})
        require(ask(screens, "sync", wrong).status == 400, "an input outside the table was accepted");
    require(ask(screens, "sync", reading(session, "tasks.delete", input({{"id", "a"}}))).status == 403 && ask(screens, "sync", reading(session, "users.list")).status == 403
        && ask(screens, "act", acting(session, "r", "tasks.list", input({}))).status == 403, "an operation ran at the wrong place");
    for (const auto& wrong : {input({{"title", "a"}, {"ownerId", "x"}}), input({}), input({{"title", "a"}, {"deadline", "明日"}}), input({{"title", std::string(501, 'a')}}), input({{"title", 1}})})
        require(ask(screens, "act", acting(session, "r1", "tasks.create", wrong)).status == 400, "a task outside the table was accepted");
    auto many = Json::array();
    for (int i = 0; i < 13; ++i) many.push_back(Json::object({{"key", "k" + std::to_string(i)}, {"op", "tasks.categories"}}));
    require(ask(screens, "sync", Json::object({{"session", session}, {"reads", many}})).status == 400 && api.asked.empty(), "a refused request reached the API");
}

void actsOnce(const Client& screens) {
    api = {};
    const auto session = connect(screens);
    api.answers["POST /api/tasks"] = {201, Json::object({{"task", task("new")}})};
    const auto wanted = acting(session, "r-1", "tasks.create", Json::object({{"title", "題"}, {"deadline", ""}, {"estimatedMinutes", nullptr}, {"category", "開発"}}));
    require(told(screens, "act", wanted).at("task").at("id") == Json("new") && api.sent == Json::object({{"title", "題"}, {"deadline", nullptr},
        {"estimatedMinutes", nullptr}, {"category", "開発"}}), "a task was not created as asked");
    require(told(screens, "act", wanted).at("repeated").as_bool() && api.asked.size() == 1, "one request created two tasks");
    require(told(screens, "act", acting(session, "r-1", "tasks.create", Json::object({{"title", "別"}}))).at("error") == Json("request_id_reused"), "a request number was used twice");

    api.answers["PATCH /api/tasks/a%2F1"] = {403, Json::object({{"error", "Forbidden"}})};
    const auto refused = ask(screens, "act", acting(session, "r-2", "tasks.edit", Json::object({{"id", "a/1"}, {"status", "done"}})));
    require(refused.status == 403 && has(refused, "not_allowed") && api.sent == Json::object({{"status", "done"}}), "a refusal is unclear");
    require(told(screens, "act", acting(session, "r-3", "tasks.edit", Json::object({{"id", "a/1"}}))).at("error") == Json("invalid_input"), "an empty change was sent");
    // The change may have been saved before the server failed.
    api.answers["DELETE /api/tasks/a%2F1"] = {503, Json::object({{"error", "Database unavailable"}})};
    const auto gone = acting(session, "r-4", "tasks.delete", Json::object({{"id", "a/1"}}));
    require(told(screens, "act", gone).at("error") == Json("unknown") && told(screens, "act", gone).at("repeated").as_bool(), "an unknown result looks known");
    api.answers["DELETE /api/tasks/b"] = {409, Json::object({{"error", "Remove the task from its sprint before deleting it"}})};
    require(has(ask(screens, "act", acting(session, "r-5", "tasks.delete", Json::object({{"id", "b"}}))), "スプリントから外してください"), "a conflict is not explained");
}

void slowsDown() {
    std::int64_t now = 1'000'000;
    front::Door door([&] { return now; });
    const auto made = services(true, {});
    portus::RequestContext request;
    actio::HttpCall call(*made, {"me", "", "", "general", actio::Access::Loopback}, {}, request);
    const actio::screens::Screen screen(call, actio::screens::Dispatch());
    const auto opened = [&] { return Json::parse(door.connect(screen, Json::object({{"contract", front::contract}})).body).at("session").as_string(); };
    const auto session = opened();
    const auto look = [&](const std::string& who) { return door.sync(screen, Json::object({{"session", who}, {"reads", Json::array()}})).status; };
    for (int i = 0; i < 60; ++i) require(look(session) == 200, "an ordinary page was slowed down");
    require(look(session) == 429, "a page may ask without end");
    now += 1000;
    require(look(session) == 200, "a page that waited was refused");
    for (int i = 0; i < 500; ++i) { ++now; opened(); }
    require(look(session) == 409, "connections grow without end");
    const auto idle = opened();
    now += 60 * 60 * 1000 + 1;
    require(look(idle) == 409, "an unused connection lived on");
}

// The declarations next to the web server may use only what the table has.
void matchesTheDeclarations() {
    std::ifstream file(std::filesystem::path(ACTIO_UI_DIR) / "actio.operations.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    if (Json::parse(text.empty() ? "null" : text) != front::describe())
        throw std::runtime_error("cpp/web/public/ui/actio.operations.json differs from the table. Replace it with:\n" + front::describe().dump());
}

void opensThePage(const Client& screens) {
    const auto page = open(screens, "/ui/tasks");
    require(page.status == 200 && has(page, "id=\"declared\" data-app=\"tasks\" data-declared") && has(page, "<script src=\"/declared.js\" defer></script>"), "the page did not open");
    require(header(open(client("general", actio::Access::Anonymous), "/ui/tasks"), "location") == "/login", "a stranger saw the page");
}
}

int main() {
    return run([] {
        const auto screens = client();
        admitsOnlyItsOwnPages(screens);
        readsWhatChanged(screens);
        refusesWhatIsNotListed(screens);
        actsOnce(screens);
        slowsDown();
        opensThePage(screens);
        matchesTheDeclarations();
    });
}
