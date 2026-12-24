// Domain: web-frontend
// GET / answers a browser with the dashboard and everything else as before.
#include "stand_in.hpp"

namespace {
using namespace screen_test;

void answer() {
    api = {};
    Json schedules = Json::array();
    for (int day = 0; day < 7; ++day) schedules.push_back(Json::object({{"title", "<b>朝会</b>"}, {"day", day}, {"period", 1}}));
    api.answers["GET /api/groups/my"] = {200, Json::object({{"groups", Json::array({Json::object({{"id", "g/1"}, {"name", "班"}})})}})};
    api.answers["GET /api/groups/g%2F1"] = {200, Json::object({{"group", Json::object({{"schedules", schedules}})}})};
    api.answers["GET /api/tasks"] = {200, Json::object({{"tasks", Json::array({Json::object({{"id", "a"}, {"title", "<b>題</b>"}, {"priority", "critical"}})})},
                                                         {"nextCursor", "次"}})};
    api.answers["GET /api/pm/projects"] = {200, Json::object({{"projects", Json::array({Json(), Json(), Json()})}})};
}

void keepsTheServiceInformation(const Client& screens) {
    answer();
    for (const char* accept : {"", "*/*", "application/json"}) {
        const auto reply = screens.send({.target = "/", .headers = {{"Accept", accept}}});
        require(reply.body == R"({"service":"actio"})" && api.asked.empty(), "a service lost its answer from /");
    }
    require(screens.get("/").body == R"({"service":"actio"})", "a caller without Accept got a page");
}

void showsTheDay(const Client& screens) {
    answer();
    const auto page = open(screens, "/");
    require(page.status == 200 && header(page, "cache-control") == "no-store" && has(page, "<h1>ダッシュボード</h1>"), "the dashboard did not open");
    require(has(page, "10:30–11:30") && has(page, "&lt;b&gt;朝会&lt;/b&gt;") && has(page, "(班)") && !has(page, "<b>朝会"), "today's schedule is wrong");
    require(has(page, "<strong>最優先</strong> &lt;b&gt;題&lt;/b&gt;") && has(page, "cursor=%E6%AC%A1"), "the open tasks are wrong");
    require(has(page, "<strong>3</strong>") && has(page, "href=\"/tasks/planning\""), "a count or a module is missing");
    require(!has(page, "モジュール管理 →") && !has(page, "class=\"card menu-card\" href=\"/admin/db\""), "a reader sees what only an administrator may open");
    require(asked("GET /api/tasks?scope=all&kind=task&status=open,in_progress,blocked,todo,doing&sort=priority&limit=10"), "the tasks were asked for differently");
    require(has(page, "id=\"help-window\"") && has(page, "ダッシュボードでは、今日のスケジュール概要"), "the help window is missing");
    const auto admin = open(client("admin"), "/");
    require(has(admin, "モジュール管理 →") && has(admin, "class=\"card menu-card\" href=\"/admin/db\""), "an administrator misses a module");
}

void turnsTheMonth(const Client& screens) {
    answer();
    const auto page = open(screens, "/?month=2028-02", "home-calendar");
    require(has(page, "2028年2月") && has(page, "\">29</div>") && !has(page, "\">30</div>"), "a leap month is wrong");
    require(has(page, "href=\"/?month=2028-01\"") && has(page, "href=\"/?month=2028-03\"") && has(page, "data-screen=\"/?month=2028-02\""), "the months do not turn");
    // 2028-02-01 is a Tuesday: one empty cell before it.
    require(has(page, "<div class=\"home-day\"></div><div class=\"home-day\"><div class=\"home-day-number\">1</div>"), "a day is under the wrong name");
    require(!asked("GET /api/pm/projects") && api.asked.size() == 2, "the calendar read more than groups");
    for (const char* month : {"2028-13", "2028-00", "0000-01", "x", "2028-1a", "%3Cb%3E"})
        require(has(open(screens, std::string("/?month=") + month, "home-calendar"), "data-screen=\"/\""), "a broken month was accepted");
}

void survivesAFailure(const Client& screens) {
    api = {};
    const auto refused = Json::object({{"error", "断りの <理由>"}});
    for (const char* path : {"GET /api/groups/my", "GET /api/tasks", "GET /api/pm/projects"}) api.answers[path] = {503, refused};
    const auto page = open(screens, "/");
    require(page.status == 200 && has(page, "断りの &lt;理由&gt;") && has(page, "再読み込み") && !has(page, "未完了のタスクはありません"), "a failure was hidden");
    require(has(page, "今日の予定はありません") && has(page, "<strong>0</strong>"), "a failure broke the page");
    require(header(open(client("general", actio::Access::Anonymous), "/"), "location") == "/login", "a stranger saw the dashboard");
}
}

int main() {
    return run([] {
        const auto screens = client();
        keepsTheServiceInformation(screens);
        showsTheDay(screens);
        turnsTheMonth(screens);
        survivesAFailure(screens);
    });
}
