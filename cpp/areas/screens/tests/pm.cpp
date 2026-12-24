// Domain: web-frontend
// The project management screens over a stand-in API: what they ask for, what they show, and what a refusal keeps.
#include <cstdio>
#include <exception>
#include <map>
#include "../../platform/tests/harness.hpp"
#include "../pm.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;
namespace pm = actio::screens::pm;

struct Api {
    std::vector<std::string> asked;
    Json sent;
    // Answers that differ from the usual ones, by "METHOD /path".
    std::map<std::string, std::pair<int, Json>> special;
    std::vector<std::string> news;
};

Api* api = nullptr;

const Json project = Json::parse(R"({"id":"p/1","name":"<b>計画</b>","source":"github","syncIntervalMinutes":15,"lastSyncedAt":"2026-12-03T00:05:07.000Z"})");
const Json task = Json::parse(R"({"id":"t1","projectId":"p/1","externalId":"7","externalUrl":"https://github.com/o/r/issues/7","title":"<i>題</i>",
    "description":"\n先頭の改行","status":"review","priority":"critical","assignees":["alice","bob"],"labels":["bug"],"dueDate":null,"milestoneName":"M3","estimatedHours":1.5})");
const Json conflict = Json::parse(R"({"id":"c1","localVersion":{"title":"こちら","labels":["a","b"],"status":"open"},"externalVersion":{"title":"外","labels":[],"status":"open"}})");
const Json synced = Json::parse(R"({"status":"error","lastSyncedAt":null,"lastResult":{"created":1,"updated":2,"closed":3,"unchanged":4,"conflicts":5,"errors":["<外部>"]}})");

Json usual(const std::string& path) {
    if (path == "/api/pm/projects") return Json::object({{"projects", Json::array({project})}});
    if (path.ends_with("/tasks")) {
        auto closed = task;
        closed.set("id", "t2");
        closed.set("status", "closed");
        closed.set("externalUrl", "javascript:alert(1)");
        return Json::object({{"tasks", Json::array({task, closed})}});
    }
    if (path.ends_with("/conflicts")) return Json::object({{"conflicts", Json::array({conflict})}});
    if (path.ends_with("/sync/status")) return synced;
    if (path.ends_with("/reminders")) return Json::parse(R"({"deadlineWarningDays":3,"dailyCheckEnabled":false,"dailyCheckTime":"09:00","overdueCheckEnabled":true})");
    if (path.ends_with("/reminders/test")) return Json::parse(R"({"warningCount":2,"overdueCount":1})");
    if (path.ends_with("/validation")) return Json::parse(R"({"score":60,"issues":[{"message":"短い","severity":"warning"}],"suggestions":["書く"]})");
    if (path.ends_with("/related-commits")) return Json::parse(R"({"relatedCommits":[{"hash":"0123456789","message":"直す","author":"a"}],"error":null})");
    if (path.ends_with("/test-coverage")) return Json::parse(R"({"testFiles":["tests/a.cpp"],"testCoverage":"found","error":null})");
    if (path.ends_with("/analytics/progress")) return Json::parse(R"({"totalTasks":3,"completedTasks":1,"completionRate":0.335,"projectedCompletionDate":null,"tasksByStatus":{"closed":1,"別":2}})");
    if (path.ends_with("/analytics/critical-path")) return Json::parse(R"({"path":[{"title":"道","assignee":"a","estimatedDays":1.5,"status":"open"}],"totalEstimatedDays":1.5,"projectedCompletionDate":"2027-01-01","riskLevel":"high"})");
    if (path.ends_with("/analytics/decomposition")) return Json::parse(R"({"recommendations":[]})");
    if (path.ends_with("/analytics/gompertz")) return Json::parse(R"({"totalBugsFound":4,"totalBugsFixed":1,"estimatedTotalBugs":6,"convergenceDate":"2027-02-01","confidenceLevel":0.9,"dataPoints":[{"date":"2026-12-01","cumulativeFound":1,"cumulativeFixed":0,"predicted":1.25}]})");
    if (path == "/api/pm/tasks/t1") return task;
    if (path == "/api/pm/projects/p%2F1") return project;
    return Json::object();
}

void addApi(actio::Area& area) {
    // These addresses belong to other tables, so the stand-in answers in front of them.
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        const auto asked = request.method + ' ' + request.target;
        api->asked.push_back(asked);
        if (!request.body.empty()) api->sent = Json::parse(request.body);
        const auto special = api->special.find(asked);
        if (special != api->special.end()) return portus::json(special->second.second, special->second.first);
        return portus::json(usual(request.path));
    });
    // Some belong to an area that is not assembled here.
    for (const char* method : {"GET", "POST", "DELETE"})
        area.route(method, "/api/pm/{rest:*}", actio::Guard::open(), [](actio::HttpCall&) { return portus::json(Json()); });
}

Client client(actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "Local user", "", "general", access};
    made->identity = identity;
    made->push->connect([](std::vector<std::string>, const Json& message) { api->news.push_back(message.at("event").as_string()); });
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

portus::Reply post(const Client& screens, std::string target, std::string body = {}, std::string parts = {}, std::string site = "same-origin") {
    Request request{.method = "POST", .target = std::move(target), .body = std::move(body), .headers = {{"Sec-Fetch-Site", std::move(site)}}};
    if (!parts.empty()) request.headers.emplace_back("X-Actio-Parts", std::move(parts));
    return screens.send(request);
}

portus::Reply part(const Client& screens, std::string target, std::string parts) {
    return screens.send({.target = std::move(target), .headers = {{"X-Actio-Parts", std::move(parts)}}});
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
void refuse(const std::string& asked, int status) { api->special[asked] = {status, Json::object({{"error", "断りの <理由>"}})}; }
void requireAsked(const std::vector<std::string>& expected, const char* wrong) { require(api->asked == expected, wrong); }

void writesValues() {
    require(pm::syncedAt(Json("2026-12-03T00:05:07.999Z")) == "2026/12/3 9:05:07" && pm::syncedAt(Json()) == "未同期", "a time reads differently");
    require(pm::oneDecimal(1.25) == "1.3" && pm::oneDecimal(1.75) == "1.8" && pm::oneDecimal(1.35) == "1.4" && pm::oneDecimal(2.5) == "2.5"
        && pm::oneDecimal(0.05) == "0.1" && pm::oneDecimal(3) == "3.0", "toFixed(1) rounds differently");
    require(pm::shown(Json()) == "-" && pm::shown(Json("")) == "-" && pm::shown(Json::array({"a", "b"})) == "a, b"
        && pm::shown(Json::array()) == "-" && pm::shown(Json(2)) == "2", "a value reads differently");
    require(pm::percent(Json(0.335)) == 34 && pm::hours(Json(0)) == "-" && pm::hours(Json(1.5)) == "1.5h", "a number reads differently");
}

void listsProjects(const Client& screens) {
    *api = {};
    const auto page = screens.get("/pm");
    require(page.status == 200 && has(page, "&lt;b&gt;計画&lt;/b&gt;") && !has(page, "<b>計画"), "a name became markup");
    require(has(page, "href=\"/pm/p%2F1\"") && has(page, "最終同期: 2026/12/3 9:05:07") && has(page, "GitHub Issues"), "a card lost something");
    requireAsked({"GET /api/pm/projects"}, "the list asked for something else");
    *api = {};
    require(has(part(screens, "/pm?new=1", "pm-head pm-create"), "新規プロジェクト") && api->asked.empty(), "the form read the list");
    *api = {};
    refuse("GET /api/pm/projects", 500);
    require(has(screens.get("/pm"), "エラー: 断りの &lt;理由&gt;"), "an unreadable list looks empty");
}

void connectsProjects(const Client& screens) {
    const std::string typed = "name=n&source=notion&owner=o&databaseId=db&notionToken=secret-1&githubToken=secret-2&minutes=30";
    *api = {};
    const auto made = post(screens, "/pm", typed, "pm-head pm-create-error pm-create pm-projects");
    require(made.status == 303 && header(made, "location") == "/pm", "a new project did not lead back");
    require(api->sent == Json::parse(R"({"name":"n","source":"notion","sourceConfig":{"databaseId":"db","token":"secret-1"},"syncIntervalMinutes":30})"),
            "the API received something else");
    require(api->news == std::vector<std::string>{"pm.changed"}, "a change was not announced");

    for (const bool swaps : {true, false}) {
        *api = {};
        refuse("POST /api/pm/projects", 400);
        const auto refused = post(screens, "/pm", typed, swaps ? "pm-head pm-create-error pm-create pm-projects" : "");
        require(refused.status == 400 && has(refused, "断りの &lt;理由&gt;") && !has(refused, "secret-"), "a refusal lost its reason or showed a token");
        // Without the form in the answer the browser keeps its own, with the token in it.
        require(has(refused, "id=\"pm-create\"") != swaps && has(refused, "value=\"db\"") != swaps, "a refusal replaced the form");
        require(api->news.empty(), "a refusal was announced");
    }
    *api = {};
    require(has(post(screens, "/pm", "name=n&source=github&repo=r&githubToken=t"), "Owner を入力してください") && api->asked == std::vector<std::string>{"GET /api/pm/projects"},
            "an incomplete form reached the API");
    *api = {};
    require(header(post(screens, "/pm/p%2F1/delete"), "location") == "/pm" && api->asked.front() == "DELETE /api/pm/projects/p%2F1", "another project was deleted");
    refuse("DELETE /api/pm/projects/p%2F1", 409);
    require(has(post(screens, "/pm/p%2F1/delete"), "エラー: 断りの &lt;理由&gt;"), "a refused deletion looks done");
}

void showsAProject(const Client& screens) {
    const std::string at = "GET /api/pm/projects/p%2F1";
    *api = {};
    const auto page = screens.get("/pm/p%2F1?status=closed&notice=synced");
    requireAsked({at, at + "/tasks", at + "/conflicts", at + "/sync/status", at + "/reminders"}, "the page asked for something else");
    require(has(page, "同期完了: 新規1件, 更新2件, 完了3件") && has(page, "前回: 新規 1 / 更新 2 / 完了 3 / 変化なし 4 / コンフリクト 5"), "the counts are wrong");
    require(has(page, "前回エラー") && has(page, "<li>&lt;外部&gt;</li>") && has(page, "未同期"), "the state of the synchronization is wrong");
    require(has(page, "全て (2)") && has(page, "レビュー中 (1)") && has(page, "未着手 (0)"), "the counts per status are wrong");
    require(has(page, "id=\"pm-task-t2\"") && !has(page, "id=\"pm-task-t1\""), "the filter is wrong");
    require(!has(page, "javascript:"), "a script became a link");
    require(has(page, "解決待ちのコンフリクト: 1件") && has(page, "<td>labels</td><td>a, b</td><td>-</td>") && !has(page, "<td>status</td>"), "a conflict shows other fields");
    require(has(page, "data-screen=\"/pm/p%2F1?status=closed\""), "the notice stays in the address");

    *api = {};
    part(screens, "/pm/p%2F1?status=open", "pm-message pm-filters pm-tasks");
    requireAsked({at, at + "/tasks"}, "a filter read more than its parts");
    *api = {};
    refuse(at, 404);
    require(screens.get("/pm/p%2F1").status == 404 && api->asked.size() == 1, "an unknown project has a page");
    *api = {};
    refuse(at + "/sync/status", 503);
    refuse(at + "/reminders", 500);
    const auto partly = screens.get("/pm/p%2F1");
    require(partly.status == 200 && !has(partly, "同期状態") && has(partly, "読み込みエラー: 断りの") && has(partly, "pm-task-t1"), "one failure hid the page");
}

void changesAProject(const Client& screens) {
    const std::string at = "/api/pm/projects/p%2F1";
    *api = {};
    require(header(post(screens, "/pm/p%2F1/sync", "return=%2Fpm%2Fp%252F1%3Fstatus%3Dopen"), "location") == "/pm/p%2F1?status=open&notice=synced", "a synchronization lost the filter");
    requireAsked({"POST " + at + "/sync"}, "a synchronization asked for something else");
    require(header(post(screens, "/pm/p%2F1/sync", "return=https%3A%2F%2Fother.test"), "location") == "/pm/p%2F1?notice=synced", "a form led to another site");
    *api = {};
    refuse("POST " + at + "/sync", 409);
    const auto busy = post(screens, "/pm/p%2F1/sync", "", "pm-message pm-tasks");
    require(busy.status == 409 && has(busy, "同期エラー: 断りの &lt;理由&gt;") && !has(busy, "pm-tasks") && api->asked.size() == 1, "a refused synchronization redrew the page");

    *api = {};
    post(screens, "/pm/p%2F1/conflicts/c%2F1", "use=keep_local");
    require(api->asked == std::vector<std::string>{"POST /api/pm/conflicts/c%2F1/resolve"} && api->sent == Json::object({{"resolution", "keep_local"}}), "a conflict was resolved differently");
    *api = {};
    post(screens, "/pm/p%2F1/conflicts/c%2F1", "use=merge");
    requireAsked({"POST /api/pm/conflicts/c%2F1/auto-merge"}, "a merge asked for something else");
    *api = {};
    refuse("POST /api/pm/conflicts/c1/auto-merge", 503);
    const auto kept = post(screens, "/pm/p%2F1/conflicts/c1", "use=merge", "pm-conflict-error pm-conflicts");
    require(kept.status == 503 && has(kept, "pm-conflict-error") && has(kept, "断りの") && !has(kept, "id=\"pm-conflicts\""), "a refused merge hid the conflict");
    require(has(post(screens, "/pm/p%2F1/conflicts/c1", "use=merge"), "解決待ちのコンフリクト: 1件"), "a browser without scripts lost the page");

    *api = {};
    require(header(post(screens, "/pm/p%2F1/reminders", "days=5&time=08%3A30&daily=1"), "location") == "/pm/p%2F1?notice=saved", "saved reminders did not lead back");
    require(api->sent == Json::parse(R"({"deadlineWarningDays":5,"dailyCheckEnabled":true,"dailyCheckTime":"08:30","overdueCheckEnabled":false})"), "other reminders were saved");
    *api = {};
    const auto preview = post(screens, "/pm/p%2F1/reminders/check", "", "pm-reminder-message pm-reminder-preview");
    require(has(preview, "納期間近 2 件・納期超過 1 件 (通知は送っていません)") && !has(preview, "id=\"pm-reminders\"") && api->news.empty(), "a check touched the settings");
}

void showsATask(const Client& screens) {
    *api = {};
    const auto window = part(screens, "/pm/p%2F1?status=review&task=t1", "pm-detail");
    requireAsked({"GET /api/pm/tasks/t1"}, "the window read the page below it");
    require(has(window, "&lt;i&gt;題&lt;/i&gt;") && has(window, "<pre>\n\n先頭の改行</pre>") && has(window, "1.5h") && has(window, "緊急"), "the window shows something else");
    require(has(window, "data-screen=\"/pm/p%2F1?status=review\""), "the window stays in the address");
    *api = {};
    api->special["GET /api/pm/tasks/t1"] = {200, Json::object({{"projectId", "other"}, {"title", "よその題"}})};
    require(!has(part(screens, "/pm/p%2F1?task=t1", "pm-detail"), "よその題"), "a task of another project opened here");

    *api = {};
    require(header(post(screens, "/pm/p%2F1/tasks/t1/validate", "return=%2Fpm%2Fp%252F1%3Fstatus%3Dopen"), "location") == "/pm/p%2F1?status=open&task=t1&validated=1"
        && api->asked == std::vector<std::string>{"POST /api/pm/tasks/t1/validate"} && api->news.empty(), "a check did not lead to its result");
    const auto checked = part(screens, "/pm/p%2F1?task=t1&validated=1", "pm-validation");
    require(has(checked, "充実度スコア: 60/100") && has(checked, "pm-issue-warning\">短い") && has(checked, "<li>書く</li>"), "the result of a check is wrong");
    refuse("POST /api/pm/tasks/t1/validate", 404);
    require(has(post(screens, "/pm/p%2F1/tasks/t1/validate", "", "pm-validation"), "検証エラー: 断りの"), "a refused check looks done");

    *api = {};
    const auto evidence = part(screens, "/pm/p%2F1?task=t1&evidence=1", "pm-evidence");
    require(has(evidence, "関連コミット (1)") && has(evidence, "<code>0123456</code> 直す") && has(evidence, "対応テストあり") && has(evidence, "tests/a.cpp"), "the evidence is wrong");
}

void showsReports(const Client& screens) {
    const std::string at = "GET /api/pm/projects/p%2F1";
    *api = {};
    const auto progress = screens.get("/pm/p%2F1/analytics?tab=x");
    requireAsked({at, at + "/analytics/progress"}, "the reports asked for something else");
    require(has(progress, "34%") && has(progress, "予測不可 (完了実績なし)") && has(progress, "<div>2</div><div>別</div>"), "the progress is wrong");
    require(has(screens.get("/pm/p%2F1/analytics?tab=critical"), "a · 1.5日 · 未着手") && has(screens.get("/pm/p%2F1/analytics?tab=critical"), "高リスク"), "the critical path is wrong");
    require(has(screens.get("/pm/p%2F1/analytics?tab=decomposition"), "分解推奨タスクはありません"), "the recommendations are wrong");
    const auto bugs = screens.get("/pm/p%2F1/analytics?tab=gompertz");
    require(has(bugs, "<td>1.3</td>") && has(bugs, "90%") && has(bugs, "2027-02-01"), "the forecast is wrong");
    refuse(at + "/analytics/gompertz", 500);
    require(has(screens.get("/pm/p%2F1/analytics?tab=gompertz"), "バグデータが不十分です"), "a missing forecast became an error");
    refuse(at, 404);
    require(screens.get("/pm/p%2F1/analytics").status == 404, "an unknown project has reports");
}

void refusesStrangers(const Client& screens) {
    const auto stranger = client(actio::Access::Anonymous);
    for (const char* target : {"/pm", "/pm/p%2F1", "/pm/p%2F1/analytics"}) {
        *api = {};
        require(header(stranger.get(target), "location") == "/login" && api->asked.empty(), "a stranger read a project");
    }
    for (const char* target : {"/pm", "/pm/a/delete", "/pm/a/sync", "/pm/a/conflicts/c", "/pm/a/reminders", "/pm/a/reminders/check", "/pm/a/tasks/t/validate"}) {
        *api = {};
        require(post(screens, target, "", "", "cross-site").status == 403 && api->asked.empty(), "another site's form was accepted");
    }
}
}

int main() try {
    Api answers;
    api = &answers;
    const auto screens = client();
    writesValues();
    listsProjects(screens);
    connectsProjects(screens);
    showsAProject(screens);
    changesAProject(screens);
    showsATask(screens);
    showsReports(screens);
    refusesStrangers(screens);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
