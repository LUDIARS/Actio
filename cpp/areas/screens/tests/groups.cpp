// Domain: web-frontend
// The group screen over a stand-in API: what it asks for, what each member may see, and who may send its forms.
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
    std::string role = "owner";
    std::map<std::string, std::pair<int, std::string>> refused;
    std::vector<std::string> asked;
    Json sent;
};
Api api;

portus::Reply answer(const portus::RequestContext& request) {
    const auto what = request.method + ' ' + request.path;
    if (const auto found = api.refused.find(what); found != api.refused.end())
        return portus::json(Json::object({{"error", found->second.second}}), found->second.first);
    if (what == "GET /api/groups/my")
        return portus::json(Json::parse(R"({"groups":[{"id":"g/1","name":"<b>班</b>","memberCount":3,"role":"leader"},{"id":"g2","name":"別","memberCount":1,"role":"custom"}]})"));
    if (what == "GET /api/groups/users/search")
        return portus::json(Json::parse(R"({"users":[{"id":"member"},{"id":"user-<i>"},{"id":"u3","name":"Aoi","email":"aoi@example.test"},{"id":"u4","email":"ren@example.test"}]})"));
    if (request.method == "GET") {
        auto group = Json::parse(R"({"id":"g/1","name":"<b>班</b>","description":"<説明>","enabledModules":[],
            "schedules":[{"id":"s","title":"<i>定例</i>","day":6,"period":10,"date":"2027-01-10","scheduleType":"oneshot"}],
            "events":[{"id":"e/1","title":"休み","date":"2027-01-01","endDate":"2027-01-03","eventType":"holiday"}]})");
        group.set("members", Json::array({Json::object({{"userId", "actio-local"}, {"name", "Unknown"}, {"email", ""}, {"role", api.role}}),
            Json::object({{"userId", "member"}, {"name", "<人>"}, {"email", "m@example.test"}, {"role", "member"}}),
            Json::object({{"userId", "head"}, {"name", "長"}, {"email", ""}, {"role", "owner"}})}));
        return portus::json(Json::object({{"group", std::move(group)}}));
    }
    return portus::json(Json::object({{"message", "ok"}}));
}

void addApi(actio::Area& area) {
    for (const auto& [method, path] : std::initializer_list<std::pair<const char*, const char*>>{{"GET", "/api/groups/my"}, {"GET", "/api/groups/users/search"},
             {"GET", "/api/groups/{id}"}, {"POST", "/api/groups/{id}/join"}, {"POST", "/api/groups/{id}/leave"}, {"POST", "/api/groups/{id}/invite"},
             {"PUT", "/api/groups/{id}/members/{memberId}/role"}})
        area.route(method, path, actio::Guard::open(), [](actio::HttpCall&) { return portus::json(Json()); });
    // Events and schedules belong to the older table, so the stand-in answers in front of it.
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        api.asked.push_back(request.method + ' ' + request.target);
        if (!request.body.empty()) api.sent = Json::parse(request.body);
        return answer(request);
    });
}

Client client(std::string role = "general", actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "Local user", "", std::move(role), access};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

portus::Reply submit(const Client& screens, std::string target, std::string body = {}, std::string site = "same-origin") {
    return screens.send({.method = "POST", .target = std::move(target), .body = std::move(body), .headers = {{"Sec-Fetch-Site", std::move(site)}}});
}

portus::Reply part(const Client& screens, std::string target, std::string parts) {
    return screens.send({.target = std::move(target), .headers = {{"X-Actio-Parts", std::move(parts)}}});
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
using Asked = std::vector<std::string>;

void showsAGroup(const Client& screens) {
    api = {};
    const auto none = screens.get("/groups");
    require(has(none, "上のプルダウンから") && has(none, "&lt;b&gt;班&lt;/b&gt; (3人 / リーダー)") && has(none, "(1人 / custom)"), "the choice is wrong");
    require(api.asked == Asked{"GET /api/groups/my"}, "a page without a group asked for one");
    require(has(none, "popovertarget=\"help-window\"") && has(none, "グループスケジュール"), "the page lost its help");
    api = {};
    const auto page = screens.get("/groups?group=g%2F1");
    require(page.status == 200 && has(page, "&lt;説明&gt;") && has(page, "&lt;i&gt;定例&lt;/i&gt;") && !has(page, "<i>定例"), "text became markup");
    require(has(page, "日 11限 (19:30–20:30)") && has(page, "2027-01-01 ~ 2027-01-03") && has(page, "メンバー (3人)"), "a row lost its time");
    require(has(page, "action=\"/groups/g%2F1/events/e%2F1/delete\""), "an id is not encoded in an address");
    require(has(page, "data-live=\"groups.changed group.member_joined"), "the lists do not listen for news");
    require(!has(page, "モジュール設定") && !has(page, "招待可能な"), "the page shows a panel nobody opened");
    require(api.asked == Asked{"GET /api/groups/my", "GET /api/groups/g%2F1"}, "the page asked for something else");
    // A part does not need the reader's other groups.
    api = {};
    part(screens, "/groups?group=g%2F1", "group-schedules group-events");
    require(api.asked == Asked{"GET /api/groups/g%2F1"}, "a part read more than it shows");
}

void hidesWhatIsNotTheirs(const Client& screens) {
    api = {.role = "member"};
    const auto plain = screens.get("/groups?group=g%2F1&open=invite");
    require(!has(plain, "/role\"") && !has(plain, "/invite\"") && !has(plain, ">メンバーを招待</a>") && api.asked.size() == 2, "a plain member may manage");
    api = {.role = "leader"};
    const auto leader = screens.get("/groups?group=g%2F1");
    require(has(leader, "/members/member/role\"") && has(leader, ">メンバーを招待</a>"), "a leader may not manage");
    require(!has(leader, "/members/head/role\"") && !has(leader, "/members/actio-local/role\""), "the owner or the reader has a role to choose");
    api = {.role = "member"};
    require(has(client("admin").get("/groups?group=g%2F1"), ">メンバーを招待</a>"), "an administrator may not manage");
    // A refused group shows nothing of itself.
    api = {.refused = {{"GET /api/groups/other", {403, "Not a member of this group"}}}};
    const auto other = screens.get("/groups?group=other");
    require(other.status == 403 && has(other, "Not a member of this group") && has(other, "id=\"groups-none\"") && !has(other, "group-members"), "a stranger saw a group");
    require(has(other, "data-screen=\"/groups\""), "a refused group stayed in the address");
}

void changesTheTimetable(const Client& screens) {
    api = {};
    require(has(screens.get("/groups?group=g%2F1&open=schedule"), "name=\"scheduleType\""), "the form did not open");
    const auto saved = submit(screens, "/groups/g%2F1/schedules", "title=%E5%AE%9A%E4%BE%8B&scheduleType=recurring&day=2&period=4&date=2027-01-14");
    require(saved.status == 303 && header(saved, "location") == "/groups?group=g%2F1", "a saved schedule did not lead back");
    require(api.asked.back() == "POST /api/groups/g%2F1/schedules" && api.sent == Json::object({{"title", "定例"}, {"day", 2}, {"period", 4},
        {"duration", 1}, {"scheduleType", "recurring"}, {"date", ""}}), "the API received another schedule");
    api = {};
    const auto dateless = submit(screens, "/groups/g%2F1/schedules", "title=%3Ci%3E&scheduleType=oneshot&day=3&period=99999999999");
    require(dateless.status == 400 && has(dateless, "日付を入力してください") && has(dateless, "value=\"&lt;i&gt;\"") && has(dateless, "<option value=\"3\" selected>木"),
            "a schedule without its date lost what was typed");
    require(std::ranges::none_of(api.asked, [](const auto& one) { return one.starts_with("POST"); }), "a schedule without its date reached the API");

    api = {.refused = {{"POST /api/groups/g%2F1/events", {403, "Not a member"}}}};
    const auto refused = submit(screens, "/groups/g%2F1/events", "title=%E7%A5%AD&date=2027-03-01&endDate=&eventType=custom&description=%3Cb%3E");
    require(refused.status == 403 && has(refused, "Not a member") && has(refused, "value=\"祭\"") && has(refused, "value=\"2027-03-01\"")
        && has(refused, "<option value=\"custom\" selected>") && has(refused, "value=\"&lt;b&gt;\""), "a refused event lost what was typed");
    require(api.sent == Json::object({{"title", "祭"}, {"date", "2027-03-01"}, {"eventType", "custom"}, {"description", "<b>"}}), "the API received another event");
    api = {};
    submit(screens, "/groups/g%2F1/events/e%2F1/delete");
    require(api.asked == Asked{"DELETE /api/groups/g%2F1/events/e%2F1"}, "a removal asked for something else");
}

void invitesPeople(const Client& screens) {
    api = {};
    const auto all = screens.get("/groups?group=g%2F1&open=invite");
    require(has(all, "user-&lt;i&gt;") && has(all, "Aoi<small>aoi@example.test</small>") && has(all, ">ren@example.test<"), "a candidate has no name");
    require(!has(all, "name=\"user\" value=\"member\""), "a member can be invited again");
    // Enter in the box names nobody: it searches and invites nobody.
    api = {};
    const auto found = submit(screens, "/groups/g%2F1/invite", "q=+AOI+&user=");
    require(found.status == 200 && has(found, "value=\"u3\"") && !has(found, "value=\"u4\"") && has(found, "value=\" AOI \""), "the search is wrong");
    require(std::ranges::none_of(api.asked, [](const auto& one) { return one.starts_with("POST"); }), "a search invited somebody");
    require(has(submit(screens, "/groups/g%2F1/invite", "q=none"), "招待可能なユーザが見つかりません"), "an empty search shows nothing");
    api = {};
    const auto invited = submit(screens, "/groups/g%2F1/invite", "q=aoi&user=u3");
    require(header(invited, "location") == "/groups?group=g%2F1&open=invite&q=aoi" && api.asked == Asked{"POST /api/groups/g%2F1/invite"}
        && api.sent == Json::object({{"userId", "u3"}}), "an invitation asked for something else");
}

void joinsAndLeaves(const Client& screens) {
    api = {};
    require(header(submit(screens, "/groups/join", "id=+g3+&return=%2Fgroups%3Fgroup%3Dg2"), "location") == "/groups?group=g2"
        && api.asked == Asked{"POST /api/groups/g3/join"}, "joining asked for something else");
    require(header(submit(screens, "/groups/join", "id=g3&return=https%3A%2F%2Fother.test%2F"), "location") == "/groups", "a form led to another site");
    api = {.refused = {{"POST /api/groups/no%2F/join", {404, "Group <not> found"}}}};
    const auto missing = submit(screens, "/groups/join", "id=no%2F&return=%2Fgroups%3Fgroup%3Dg2");
    require(missing.status == 404 && has(missing, "Group &lt;not&gt; found") && has(missing, "value=\"no/\"") && has(missing, "id=\"group-members\""), "a refused group closed the open one");
    api = {};
    require(header(submit(screens, "/groups/g%2F1/leave"), "location") == "/groups" && api.asked == Asked{"POST /api/groups/g%2F1/leave"}, "leaving asked for something else");
    submit(screens, "/groups/g%2F1/members/m%2F1/role", "role=leader");
    require(api.asked.back() == "PUT /api/groups/g%2F1/members/m%2F1/role" && api.sent == Json::object({{"role", "leader"}}), "a role change asked for something else");
}

void refusesStrangers(const Client& screens) {
    for (const char* target : {"/groups/join", "/groups/a/schedules", "/groups/a/events", "/groups/a/events/b/delete", "/groups/a/invite", "/groups/a/members/b/role", "/groups/a/leave"}) {
        api = {};
        require(submit(screens, target, "id=a&user=b&role=leader", "cross-site").status == 403 && api.asked.empty(), "another site's form was accepted");
        require(header(submit(client("general", actio::Access::Anonymous), target), "location") == "/login" && api.asked.empty(), "a stranger changed a group");
    }
}
}

int main() try {
    const auto screens = client();
    showsAGroup(screens);
    hidesWhatIsNotTheirs(screens);
    changesTheTimetable(screens);
    invitesPeople(screens);
    joinsAndLeaves(screens);
    refusesStrangers(screens);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
