// Domain: web-frontend
// The chat screen over a stand-in API: what it asks for, what it shows and to whom, and what a refusal keeps.
#include <cstdio>
#include <exception>
#include "../../platform/tests/harness.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;

struct Api {
    std::vector<std::string> asked;
    Json sent;
    // The answer to anything that changes something.
    int status = 200;
    bool manages = true, member = true;
    std::string mode = "discord";
    bool registered = false;
};

Api* api = nullptr;

Json state() {
    const auto review = Json::object({{"title", "<b>題</b>"}, {"purpose", "\n目的"}, {"change", "変更"}, {"acceptance", Json::array({"一", "二"})},
        {"questions", Json::array({"<i>問い</i>"})}, {"concerns", Json::array()}});
    const auto intake = [&](const char* id, Json own, Json task, bool deleted) {
        return Json::object({{"id", id}, {"revision", 4}, {"state", "needs_review"}, {"content", "\n<u>本文</u>"}, {"sourceDeleted", deleted},
            {"taskId", std::move(task)}, {"reviewError", nullptr}, {"review", std::move(own)}});
    };
    const auto operation = [](const char* id, const char* now) {
        return Json::object({{"id", id}, {"state", now}, {"kind", "message"}, {"error", "fetch failed"}});
    };
    return Json::object({{"mode", api->mode}, {"canManage", api->manages}, {"diConfigured", false},
        {"connections", Json::array({Json::object({{"platform", "discord"}, {"workspaceId", "\"100\""}, {"backlogChannelId", "200"},
            {"tokenRef", "ACTIO_DISCORD_A"}, {"dailyAt", "08:30"}, {"timezone", "UTC"}, {"enabled", true}, {"revision", 7}})})},
        {"intakes", Json::array({intake("aaaa", review, api->registered ? Json("t1") : Json(), false), intake("bbbbccccdddd", {}, {}, true)})},
        {"channels", Json::array({Json::object({{"id", "200"}, {"parentId", nullptr}}), Json::object({{"id", "9"}, {"parentId", "200"}})})},
        {"surfaces", Json::array({Json::object({{"sprintId", "s1"}, {"state", "pending"}, {"logCaughtUp", false}})})},
        {"discussionSettings", Json::array({Json::object({{"channelId", "200"}, {"enabled", true}, {"revision", 3}})})},
        {"health", Json::array({Json::object({{"error", "確認 <1>"}, {"at", "2026-12-31T09:00:00.000Z"}}), Json::object({{"error", nullptr}, {"at", ""}})})},
        {"discussionHealth", Json::array()},
        {"outbox", Json::array({operation("e1", "unknown"), operation("e2", "queued")})}});
}

Json log() {
    const auto message = [](const char* id, bool deleted, Json files) {
        return Json::object({{"id", id}, {"content", "<s>会話</s>"}, {"deleted", deleted}, {"bot", false}, {"occurredAt", "2026-12-31T09:00:00.000Z"},
            {"editedAt", nullptr}, {"url", "javascript:alert(1)"}, {"attachments", std::move(files)}});
    };
    const auto file = Json::object({{"name", "図"}, {"url", "https://example.test/a.png"}});
    return Json::object({{"messages", Json::array({message("1", false, Json::array({file})), message("2", true, Json::array({file}))})},
        {"total", 120}, {"cursor", Json::object({{"complete", true}, {"at", "2026-12-31T09:00:00.000Z"}})}});
}

void addApi(actio::Area& area) {
    // These addresses belong to other areas, so the stand-in answers in front of them.
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        api->asked.push_back(request.method + ' ' + request.target);
        if (request.method != "GET") {
            api->sent = Json::parse(request.body);
            if (api->status != 200) return portus::json(Json::object({{"error", "断りの <理由>"}}), api->status);
            return portus::json(Json::object({{"id", "at-team-1"}}));
        }
        if (request.path == "/api/teams") return portus::json(Json::object({{"teams", Json::array({Json::object({{"id", "a/1"}, {"name", "<班>"}})})}}));
        if (!api->member) return portus::json(Json::object({{"error", "Forbidden"}}), 403);
        return portus::json(request.path.ends_with("/state") ? state() : log());
    });
    // The addresses that the chat area would add.
    for (const char* path : {"/api/teams/{teamId}/chat/state", "/api/teams/{teamId}/chat/logs/{channel}"})
        area.route("GET", path, actio::Guard::open(), [](actio::HttpCall&) { return portus::Reply{}; });
    for (const char* path : {"/api/teams/chat/local-team", "/api/teams/chat/local-project", "/api/teams/{teamId}/chat/commands",
                             "/api/teams/{teamId}/chat/intakes/{id}/confirm", "/api/teams/{teamId}/chat/outbox/{id}/retry"})
        area.route("POST", path, actio::Guard::open(), [](actio::HttpCall&) { return portus::Reply{}; });
    for (const char* path : {"/api/teams/{teamId}/chat/connection", "/api/teams/{teamId}/chat/discussion/{channel}"})
        area.route("PUT", path, actio::Guard::open(), [](actio::HttpCall&) { return portus::Reply{}; });
}

Client client(actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "Local user", "", "general", access};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

portus::Reply post(const Client& screens, std::string target, std::string body, std::string site = "same-origin", std::string parts = {}) {
    Request request{.method = "POST", .target = std::move(target), .body = std::move(body), .headers = {{"Sec-Fetch-Site", std::move(site)}}};
    if (!parts.empty()) request.headers.emplace_back("X-Actio-Parts", std::move(parts));
    return screens.send(request);
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
const std::string here = "return=%2Ftasks%2Fchat%3FteamId%3Da%252F1%26channel%3D200%26offset%3D50&";

void showsATeam(const Client& screens) {
    *api = {};
    const auto empty = screens.get("/tasks/chat");
    require(empty.status == 200 && has(empty, "&lt;班&gt;</option>") && !has(empty, "チャット接続") && api->asked.size() == 1, "the page without a team asked for one");

    *api = {};
    const auto page = screens.get("/tasks/chat?teamId=a%2F1&channel=200&q=a%26b&offset=50&notice=%3Cb%3E");
    require(page.status == 200 && api->asked == std::vector<std::string>{"GET /api/teams", "GET /api/teams/a%2F1/chat/state",
        "GET /api/teams/a%2F1/chat/logs/200?offset=50&q=a%26b"}, "the page asked for something else");
    require(!has(page, "<b>題") && !has(page, "<u>本文") && !has(page, "<i>問い") && !has(page, "<s>会話") && !has(page, "<1>") && !has(page, "javascript:"),
            "a value became markup or an address");
    require(has(page, "確認 &lt;1&gt;（12/31(木) 18:00）"), "a time is not in Japan time");
    require(has(page, "value=\"&quot;100&quot;\" required") && has(page, "name=\"revision\" value=\"7\"") && has(page, "name=\"enabled\" value=\"1\" checked>受付"),
            "the stored connection is not in its form");
    require(has(page, "<pre>\n\n&lt;u&gt;") && has(page, "name=\"purpose\">\n\n目的</textarea>") && has(page, ">\n一\n二</textarea>"), "a text lost its first line break");
    require(has(page, "<summary>bbbbcccc — needs_review</summary>") && has(page, "元投稿は削除されています") && has(page, "<button disabled>内容を確認"),
            "a deleted source can be registered");
    require(has(page, "discussion/200\"") && has(page, "data-auto checked>議論に乗る"), "the discussion switch lost its value");
    require(has(page, "添付: 図") && page.body.find("添付: 図") == page.body.rfind("添付: 図"), "a deleted message shows its files");
    require(has(page, "channel=200&amp;q=a%26b\" data-swap") && has(page, "offset=100"), "the pages of the log have no address");
    require(has(page, "chat-retry-e1") && !has(page, "chat-retry-e2"), "a delivery under way can be sent again");
    require(has(page, "/api/chat/commands/discord/a/1/interactions"), "the address for Discord is missing");
    // A broken offset never reaches the API.
    *api = {};
    screens.get("/tasks/chat?teamId=a&channel=200&offset=-1x");
    require(api->asked.back() == "GET /api/teams/a/chat/logs/200?offset=0", "a broken offset reached the API");
}

void showsOnlyWhatIsAllowed(const Client& screens) {
    *api = {.manages = false};
    const auto page = screens.get("/tasks/chat?teamId=a&channel=200");
    for (const char* control : {"チャット接続", "コマンドを登録", "プロジェクトを登録", "内容を確認して", "議論に乗る</label>", "再送を許可"})
        require(!has(page, control), "a member sees a control of the leader");
    require(has(page, "&lt;s&gt;会話"), "a member lost the log");
    *api = {.mode = "concordia"};
    require(!has(screens.get("/tasks/chat?teamId=a"), "コマンドを登録"), "the commands need a Bot of this service");
    *api = {.member = false};
    const auto stranger = screens.get("/tasks/chat?teamId=a&channel=200");
    require(stranger.status == 403 && has(stranger, "<p role=\"alert\">Forbidden</p>") && !has(stranger, "受付と内容確認") && api->asked.size() == 2,
            "a stranger saw a team");
    *api = {};
    require(header(client(actio::Access::Anonymous).get("/tasks/chat?teamId=a"), "location") == "/login" && api->asked.empty(), "the page opened without a login");
}

void buildsOnlyWhatIsAsked(const Client& screens) {
    *api = {};
    screens.send({.target = "/tasks/chat?teamId=a&channel=200", .headers = {{"X-Actio-Parts", "chat-message chat-delivery"}}});
    require(api->asked == std::vector<std::string>{"GET /api/teams/a/chat/state"}, "a part read the log");
    *api = {};
    screens.send({.target = "/tasks/chat?teamId=a&channel=200", .headers = {{"X-Actio-Parts", "chat-page"}}});
    require(api->asked.size() == 3, "the whole page misses a part");
}

void sendsForms(const Client& screens) {
    const std::string team = "/tasks/chat/a%2F1", base = "/api/teams/a%2F1/chat";
    const auto sends = [&](std::string target, std::string body, std::string asked, const Json& sent, const char* wrong) {
        *api = {};
        const auto reply = post(screens, team + target, here + body);
        require(reply.status == 303 && api->asked == std::vector<std::string>{asked} && api->sent == sent, wrong);
        require(header(reply, "location").starts_with("/tasks/chat?teamId=a%2F1&channel=200&offset=50"), "a change led to another place");
    };
    // As the browser does, an empty field is left out and text keeps its spaces; the API trims what it stores.
    sends("/connection", "revision=7&platform=slack&workspaceId=+T1&backlogChannelId=C1&categoryId=&archiveCategoryId=&tokenRef=&dailyAt=09%3A00&timezone=UTC&enabled=1",
        "PUT " + base + "/connection", Json::object({{"revision", 7}, {"connection", Json::object({{"platform", "slack"}, {"workspaceId", " T1"},
            {"backlogChannelId", "C1"}, {"dailyAt", "09:00"}, {"timezone", "UTC"}, {"enabled", true}, {"joinDiscussion", false}})}}), "the connection was sent wrongly");
    sends("/project", "code=A&name=B", "POST /api/teams/chat/local-project", Json::object({{"code", "A"}, {"name", "B"}, {"teamIds", Json::array({"a/1"})}}),
        "the project was sent wrongly");
    sends("/commands", "", "POST " + base + "/commands", Json::object(), "the commands were not asked for");
    sends("/discussion/200", "revision=3", "PUT " + base + "/discussion/200", Json::object({{"enabled", false}, {"revision", 3}}), "the switch did not go off");
    sends("/discussion/200", "revision=3&enabled=1", "PUT " + base + "/discussion/200", Json::object({{"enabled", true}, {"revision", 3}}), "the switch did not go on");
    sends("/intakes/aaaa", "revision=4&title=T&purpose=P&change=a%0D%0Ab&acceptance=+x+%0D%0A%0D%0Ay&reviewNote=N", "POST " + base + "/intakes/aaaa/confirm",
        Json::object({{"title", "T"}, {"purpose", "P"}, {"change", "a\nb"}, {"acceptance", Json::array({"x", "y"})}, {"reviewNote", "N"}, {"revision", 4}}),
        "the request was registered wrongly");
    sends("/outbox/e1", "expectedState=unknown&checked=1&reason=R", "POST " + base + "/outbox/e1/retry",
        Json::object({{"expectedState", "unknown"}, {"checkedExternalState", true}, {"reason", "R"}}), "the retry was sent wrongly");
    *api = {};
    const auto made = post(screens, "/tasks/chat/team", "name=N&return=https%3A%2F%2Fother.test%2F");
    require(header(made, "location") == "/tasks/chat?teamId=at-team-1" && api->sent == Json::object({{"name", "N"}}), "a new team did not open");
    *api = {};
    require(header(post(screens, "/tasks/chat/b/commands", here), "location") == "/tasks/chat?teamId=b&notice=commands", "a form led to another team");
}

void keepsWhatWasTyped(const Client& screens) {
    *api = {.status = 409};
    const auto intake = post(screens, "/tasks/chat/a%2F1/intakes/aaaa", here + "revision=2&title=%3Ci%3E&purpose=kept&change=c&acceptance=q&reviewNote=n",
                             "same-origin", "chat-message chat-intake-aaaa chat-delivery");
    require(intake.status == 409 && has(intake, "<p role=\"alert\">断りの &lt;理由&gt;</p>") && has(intake, ">\n&lt;i&gt;</textarea>") && has(intake, ">\nkept</textarea>"),
            "a refusal lost what was typed");
    // The older revision stays, so that sending again cannot overwrite what changed in between.
    require(has(intake, "name=\"revision\" value=\"2\"") && has(intake, "id=\"intake-aaaa\" open"), "a refusal moved to the newer revision");
    require(intake.body.find("role=\"alert\">断り") == intake.body.rfind("role=\"alert\">断り"), "one refusal is shown twice");
    const auto connection = post(screens, "/tasks/chat/a%2F1/connection", here + "revision=6&platform=slack&workspaceId=W&dailyAt=x");
    require(has(connection, "value=\"slack\" selected") && has(connection, "value=\"W\"") && has(connection, "name=\"enabled\" value=\"1\" >受付"),
            "a refused connection went back to what is stored");
    const auto retry = post(screens, "/tasks/chat/a%2F1/outbox/e1", here + "checked=1&reason=why");
    require(has(retry, "value=\"1\" required checked>") && has(retry, "\nwhy</textarea>"), "a refused retry lost its reason");
    // Someone else was faster: the form is gone, but the refusal is still told.
    *api = {.status = 409, .registered = true};
    require(has(post(screens, "/tasks/chat/a%2F1/intakes/aaaa", here), "<div id=\"chat-message\"><p role=\"alert\">断り"), "a refusal was swallowed");
}

void refusesStrangers(const Client& screens) {
    for (const char* target : {"/tasks/chat/team", "/tasks/chat/a/connection", "/tasks/chat/a/commands", "/tasks/chat/a/project",
                               "/tasks/chat/a/discussion/200", "/tasks/chat/a/intakes/aaaa", "/tasks/chat/a/outbox/e1"}) {
        *api = {};
        require(post(screens, target, "name=x", "cross-site").status == 403 && api->asked.empty(), "another site's form was accepted");
    }
}
}

int main() try {
    Api stand;
    api = &stand;
    const auto screens = client();
    showsATeam(screens);
    showsOnlyWhatIsAllowed(screens);
    buildsOnlyWhatIsAsked(screens);
    sendsForms(screens);
    keepsWhatWasTyped(screens);
    refusesStrangers(screens);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
