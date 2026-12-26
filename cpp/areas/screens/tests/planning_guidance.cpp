// Domain: web-frontend
// The support plan inside /tasks/planning over a stand-in API: how its form is put together again, what a confirmation
// is worth after a change, and when a plan can be saved or handed over. The words of the assessment are made up.
#include <algorithm>
#include <cstdio>
#include <exception>
#include <map>
#include "portus/event_loop.hpp"
#include "portus/net.hpp"
#include "../../platform/tests/harness.hpp"
#include "../planning_guidance_form.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;
using namespace actio::screens;

const Json tasks = Json::array({
    Json::object({{"id", "a"}, {"title", "<b>一</b>"}, {"status", "open"}, {"projectId", "At"}, {"fingerprint", "f-a"}, {"description", "もとの目的"}, {"requirements", "条件\n二つ目"}}),
    Json::object({{"id", "b"}, {"title", "二"}, {"status", "done"}, {"projectId", nullptr}, {"fingerprint", "f-b"}, {"description", nullptr}, {"requirements", nullptr}})});

Json point(Json more = Json::object()) {
    auto made = Json::object({{"id", "p-1"}, {"title", "試せる"}, {"phase", "provisional"}, {"taskIds", Json::array({"b", "a"})}, {"dependsOn", Json::array()},
        {"criteria", Json::array({Json::object({{"text", "開く"}, {"verified", true}, {"evidence", "記録"}}), Json::object({{"text", "探す"}, {"verified", true}, {"evidence", "記録 2"}})})},
        {"taskFingerprints", Json::object({{"a", "f-a"}, {"b", "f-b"}})}});
    for (const auto& [key, value] : more.members()) made.set(key, value);
    return made;
}

Json input(Json points = Json::array(), Json definitions = Json::array()) {
    return Json::object({{"projectId", nullptr}, {"sprintId", nullptr}, {"goal", Json::object({{"audience", "人"}, {"outcome", "\n変化"}, {"successSignal", "観測"}})},
        {"checkpoints", std::move(points)}, {"definitions", std::move(definitions)}, {"deferred", Json::array({"後で", "いつか"})}, {"staleDays", 3}});
}

// The fields a browser would send for a page, by reading them back out of it.
using Sent = std::vector<std::pair<std::string, std::string>>;
std::string unescape(std::string text) {
    for (const auto& [from, to] : {std::pair("&lt;", "<"), std::pair("&gt;", ">"), std::pair("&quot;", "\""), std::pair("&#39;", "'"), std::pair("&amp;", "&")})
        for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + 1)) text.replace(at, std::string_view(from).size(), to);
    return text;
}
std::string attribute(std::string_view tag, std::string_view name) {
    const auto start = tag.find(' ' + std::string(name) + "=\"");
    if (start == std::string_view::npos) return {};
    const auto from = start + name.size() + 3;
    return unescape(std::string(tag.substr(from, tag.find('"', from) - from)));
}
Sent fieldsOf(std::string_view page) {
    Sent all;
    std::string list;
    for (auto at = page.find('<'); at != std::string_view::npos; at = page.find('<', at + 1)) {
        const auto end = page.find('>', at);
        const auto tag = page.substr(at, end - at);
        if (tag.starts_with("<input")) {
            if (attribute(tag, "type") != "checkbox" || tag.ends_with(" checked")) all.emplace_back(attribute(tag, "name"), attribute(tag, "value"));
        } else if (tag.starts_with("<textarea")) {
            all.emplace_back(attribute(tag, "name"), unescape(std::string(page.substr(end + 2, page.find("</textarea>", end) - end - 2))));
        } else if (tag.starts_with("<select")) {
            list = attribute(tag, "name");
        } else if (tag.starts_with("<option") && tag.ends_with(" selected")) {
            all.emplace_back(list, attribute(tag, "value"));
        }
    }
    return all;
}
std::string body(const Sent& fields) {
    std::string text;
    for (const auto& [name, value] : fields) text += (text.empty() ? "" : "&") + portus::percent_encode_component(name) + '=' + portus::percent_encode_component(value);
    return text;
}
void put(Sent& fields, std::string_view name, std::string value) {
    for (auto& field : fields) if (field.first == name) { field.second = std::move(value); return; }
    fields.emplace_back(name, std::move(value));
}
void drop(Sent& fields, std::string_view name) { std::erase_if(fields, [&](const auto& field) { return field.first == name; }); }

Sent opened(const Json& plan, std::string task = {}, const Json& now = tasks) {
    return fieldsOf(guidanceFields({plan, std::move(task)}, now, true, false).str());
}
Json back(const Sent& fields, const Json& now = tasks) { return readGuidanceForm(body(fields), now).input; }

void returnsWhatItShowed() {
    const auto gone = point(Json::object({{"id", "p-2"}, {"taskIds", Json::array({"a", "消えた"})}, {"dependsOn", Json::array({"p-1", "無い"})}, {"criteria", Json::array()}}));
    const auto plan = input(Json::array({point(), gone}), Json::array({Json::object({{"taskId", "b"}, {"outcome", "\"引用\" & <i>"}, {"acceptance", Json::array({"一", "二"})}, {"outOfScope", Json::array()}})}));
    for (const char* open : {"", "a", "b"}) require(back(opened(plan, open)) == plan, "an untouched form changed the plan");
    // CRLF, as a browser sends it without a script, is the same text.
    auto fields = opened(plan);
    put(fields, "outcome", "\r\n変化");
    require(back(fields) == plan, "a line break of the browser became a change");
    require(guidanceFields({plan, {}}, tasks, true, false).str().contains("参照できないタスク: 消えた"), "a lost task is hidden");
    require(!guidanceFields({plan, "b"}, tasks, true, false).str().contains("<b>一"), "a title became markup");
    require(guidanceFields({plan, {}}, tasks, false, false).str().contains("<fieldset class=\"planning-form\" disabled>"), "a reader can write");
}

void readsDefinitions() {
    auto fields = opened(input(), "a");
    put(fields, "definition.outcome", "新しい目的");
    const auto one = back(fields).at("definitions");
    // Only what was typed is split into lines; the rest stays as the task says it.
    require(one == Json::array({Json::object({{"taskId", "a"}, {"outcome", "新しい目的"}, {"acceptance", Json::array({"条件\n二つ目"})}, {"outOfScope", Json::array()}})}), "a definition was read wrongly");
    put(fields, "definition.acceptance", " 一 \n\n二");
    const auto tidy = tidyGuidance(back(fields));
    require(tidy.at("definitions").items()[0].at("acceptance") == Json::array({"一", "二"}), "the lines were not tidied");
    const auto stored = input(Json::array(), Json::array({Json::object({{"taskId", "a"}, {"outcome", "x"}, {"acceptance", Json::array()}, {"outOfScope", Json::array()}}),
        Json::object({{"taskId", "b"}, {"outcome", "y"}, {"acceptance", Json::array()}, {"outOfScope", Json::array()}})}));
    fields = opened(stored, "a");
    put(fields, "definition.outcome", "z");
    const auto moved = back(fields).at("definitions").items();
    require(moved.size() == 2 && moved[0].at("taskId") == Json("b") && moved[1].at("outcome") == Json("z"), "an edited definition is not the last one");
}

const Json& verified(const Json& plan, std::size_t index) { return plan.at("checkpoints").items()[0].at("criteria").items()[index].at("verified"); }

void takesConfirmationsBack() {
    const auto plan = input(Json::array({point()}));
    auto fields = opened(plan);
    put(fields, "p0.0.text", "開く (直した)");
    require(verified(back(fields), 0) == Json(false) && verified(back(fields), 1) == Json(true), "a changed condition stayed confirmed");
    fields = opened(plan);
    put(fields, "p0.1.evidence", "別の記録");
    require(verified(back(fields), 1) == Json(false), "changed evidence stayed confirmed");
    // Typed and ticked in one go is a confirmation of what was typed.
    fields = opened(input(Json::array({point(Json::object({{"criteria", Json::array({Json::object({{"text", ""}, {"verified", false}, {"evidence", ""}})})}, {"taskFingerprints", Json::object()}}))})));
    put(fields, "p0.0.verified", "1");
    require(verified(back(fields), 0) == Json(false), "something was confirmed without evidence");
    put(fields, "p0.0.evidence", "記録");
    auto read = back(fields);
    require(verified(read, 0) == Json(true) && read.at("checkpoints").items()[0].at("taskFingerprints") == Json::object({{"a", "f-a"}, {"b", "f-b"}}), "a confirmation does not name the tasks it saw");

    // The task changed since: an untouched plan says nothing new, and confirming one condition takes back the other.
    auto later = tasks.items();
    later[0].set("fingerprint", "f-a2");
    const Json now(later);
    fields = opened(plan, "", now);
    require(back(fields, now) == plan, "a changed task was confirmed by itself");
    fields = opened(input(Json::array({point(Json::object({{"criteria", Json::array({Json::object({{"text", "開く"}, {"verified", false}, {"evidence", "記録"}}),
        Json::object({{"text", "探す"}, {"verified", true}, {"evidence", "記録 2"}})})}}))})), "", now);
    put(fields, "p0.0.verified", "1");
    read = back(fields, now);
    require(verified(read, 0) == Json(true) && verified(read, 1) == Json(false)
        && read.at("checkpoints").items()[0].at("taskFingerprints").at("a") == Json("f-a2"), "an old confirmation passed for the changed task");
    // Other tasks: nothing has been seen of them.
    fields = opened(plan);
    drop(fields, "p0.tasks");
    fields.emplace_back("p0.tasks", "b");
    read = back(fields).at("checkpoints").items()[0];
    require(read.at("taskIds") == Json::array({"b"}) && read.at("taskFingerprints") == Json::object(), "other tasks kept the old confirmation");
}

void reshapes() {
    GuidanceForm form{input(Json::array({point(), point(Json::object({{"id", "p-2"}, {"dependsOn", Json::array({"p-1"})}}))})), {}};
    const auto points = [&] { return form.input.at("checkpoints").items(); };
    require(reshape(form, "point-add") && points().size() == 3 && points()[2].at("phase") == Json("ux") && points()[2].at("id").as_string().size() == 36, "no point was added");
    require(reshape(form, "criterion-add:2") && points()[2].at("criteria").items().size() == 1, "no condition was added");
    require(reshape(form, "criterion-drop:0:0") && points()[0].at("criteria").items().size() == 1 && points()[0].at("criteria").items()[0].at("text") == Json("探す"), "another condition was dropped");
    require(reshape(form, "task-drop:1:a") && points()[1].at("taskIds") == Json::array({"b"}) && points()[1].at("taskFingerprints") == Json::object(), "a task was not taken off");
    require(reshape(form, "point-drop:0") && points().size() == 2 && points()[0].at("dependsOn") == Json::array(), "a dropped point is still waited for");
    const auto before = form.input;
    for (const char* wrong : {"point-drop:9", "point-drop", "point-drop:-1", "criterion-drop:0", "criterion-drop:0:7", "task-drop:0", "criterion-add:x"})
        require(reshape(form, wrong) && form.input == before, "a broken button changed the plan");
    require(!reshape(form, "save") && !reshape(form, ""), "another button counted as a change of shape");
    form.input.set("definitions", Json::array({Json::object({{"taskId", "a:b"}})}));
    require(reshape(form, "definition-drop:a:b") && form.input.at("definitions").items().empty(), "a definition was not taken off");
    for (int i = 0; i < 60; ++i) reshape(form, "point-add");
    require(points().size() == 50, "a plan grew past what the API takes");
}

// ---- The page ----

struct Api {
    std::vector<std::string> asked;
    Json sent;
    std::string role = "leader";
    std::map<std::string, int> broken;
    bool saved = true;
    bool halted = false;  // the running batch waits for a person
    bool linked = false;  // batches go over the service link, and the last one waits for the owner's approval
};
Api* api = nullptr;

const std::string planning = "/api/teams/t%2F1/planning", support = planning + "/terpsichore";
const std::string address = "/tasks/planning?teamId=t%2F1";

Json report(std::string source = "s1") {
    return Json::object({{"generatedAt", "2026-12-31T09:00:00.000Z"}, {"sourceFingerprint", source}, {"goalGaps", Json::array()}, {"provisionalState", "pending"}, {"uxState", "undefined"},
        {"nextActions", Json::array({"<u>見本の行動</u>"})}, {"checkpoints", Json::array()}, {"sprints", Json::array()}, {"candidateTaskIds", Json::array({"a"})},
        {"backlog", Json::array({Json::object({{"taskId", "a"}, {"title", "<b>一</b>"}, {"state", "ready"}, {"gaps", Json::array()}, {"blockers", Json::array()}, {"definitionDraft", "\n見本"}, {"splitSuggested", false}})})},
        {"deferred", Json::array()}, {"retroLessons", Json::array()}});
}

Json answer(const portus::RequestContext& request) {
    const auto& path = request.path;
    const auto project = request.query_first("projectId").value_or("");
    auto plan = input();
    if (!project.empty()) plan.set("projectId", project);
    if (path == "/api/teams") return Json::object({{"teams", Json::array({Json::object({{"id", "t/1"}, {"name", "班"}, {"role", api->role}})})}});
    if (path == planning) return Json::object({{"tasks", tasks}, {"sprints", Json::array()}, {"groups", Json::array()}, {"suggestions", Json::array()}});
    if (path == "/api/teams/t%2F1/projects") return Json::object({{"projects", Json::array({Json::object({{"code", "At"}, {"name", "<見本>"}})})}});
    if (path == "/api/tasks") return Json::object({{"current_sprint", nullptr}, {"tasks", Json::array()}});
    if (path == "/api/teams/t%2F1/members") return Json::object({{"members", Json::array()}});
    if (path == support + "/plan" && request.method == "GET")
        return Json::object({{"plan", api->saved ? Json::object({{"revision", 4}}) : Json()}, {"input", plan}, {"report", report()}, {"warning", nullptr}});
    if (path == support + "/plan") return Json::object({{"plan", Json::object({{"revision", 5}})}, {"report", report()}});
    if (path == support + "/assess") return Json::object({{"report", report("s2")}});
    if (path == support + "/advice") return Json::object({{"cards", Json::array({Json::object({{"id", "1"}, {"judgment", "<i>判断</i>"}, {"rationale", "根拠"}, {"confidence", 0.55}, {"sourceRef", "r"}})})}});
    if (path == support + "/execution/preview") return Json::object({{"planRevision", 4}, {"sourceFingerprint", "s1"}, {"tasks", Json::array({Json::object({{"id", "a"}, {"title", "<b>一</b>"}})})}});
    if (path == support + "/execution/templates" && api->linked) return Json::object({{"templates", Json::array()}, {"chosenOnApproval", true}});
    if (path == support + "/execution/templates") return Json::object({{"templates", Json::array({Json::object({{"callName", "impl"}, {"title", "実装"}})})}});
    const auto run = Json::object({{"id", "e"}, {"state", "running"}, {"runId", "run-1"}, {"taskIds", Json::array({"a"})}});
    if (path == support + "/execution" && request.method == "POST") return Json::object({{"execution", run}});
    if (path == support + "/execution" && api->linked)
        return Json::object({{"execution", run}, {"remoteStatus", "awaiting-approval"}, {"remoteReason", "<i>前の理由"}, {"remainingTaskIds", Json::array({"a"})}});
    if (path == support + "/execution" && api->halted)
        return Json::object({{"execution", run}, {"remoteStatus", "blocked"}, {"remainingTaskIds", Json::array({"a"})}});
    if (path == support + "/execution") return Json::object({{"execution", nullptr}, {"remoteStatus", nullptr}, {"remainingTaskIds", Json::array()}});
    return Json::object();
}

void addApi(actio::Area& area) {
    // Other areas own these addresses. They only have to exist here; the stand-in answers in front of them.
    for (const char* method : {"GET", "POST", "PUT"})
        area.route(method, "/api/teams/{rest:*}", actio::Guard::user(), [](actio::HttpCall&) { return portus::text("", 404); }, {.maxBodyBytes = 1024 * 1024});
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        api->asked.push_back(request.method + ' ' + request.target);
        if (request.method != "GET") api->sent = Json::parse(request.body);
        if (const auto at = api->broken.find(request.method + ' ' + request.path); at != api->broken.end())
            return portus::json(Json::object({{"error", "断りの <理由>"}}), at->second);
        return portus::json(answer(request));
    });
}

Client client(actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "Local user", "", "general", access};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
bool asked(std::string_view text) { return std::ranges::any_of(api->asked, [&](const std::string& one) { return one.starts_with(text); }); }

const std::string every = "guidance-message guidance-form guidance-report guidance-cards guidance-when guidance-execution guidance-gate";
portus::Reply post(const Client& screens, std::string target, const Sent& fields, std::string parts = every, std::string site = "same-origin") {
    Request request{.method = "POST", .target = std::move(target), .body = body(fields), .headers = {{"Sec-Fetch-Site", std::move(site)}}};
    if (!parts.empty()) request.headers.emplace_back("X-Actio-Parts", std::move(parts));
    return screens.send(request);
}
// The plan's form as the page shows it, with a button pressed.
Sent formOf(const portus::Reply& page, std::string_view id = "<form id=\"guidance-form\"") {
    const auto from = page.body.find(id);
    require(from != std::string::npos, "a form is missing");
    return fieldsOf(std::string_view(page.body).substr(from, page.body.find("</form>", from) - from));
}
Sent press(Sent fields, std::string button) {
    fields.emplace_back("do", std::move(button));
    return fields;
}

void standsInThePlan(const Client& screens) {
    *api = {};
    const auto page = screens.get(address);
    require(page.status == 200 && has(page, "&lt;u&gt;見本の行動") && has(page, "評価日時: 12/31(木) 18:00") && !has(page, "<b>一</b>"), "the plan is not on the page");
    require(!asked("GET " + support + "/execution") && has(page, "対象プロジェクトを選択してください"), "a hand-over without a project was asked for");
    // Someone writes here while another part changes the backlog.
    *api = {};
    const auto other = screens.send({.target = address, .headers = {{"X-Actio-Parts", "planning-musa planning-guidance planning-view planning-table"}}});
    require(!has(other, "id=\"planning-guidance\"") && !asked("GET " + support), "a change of the backlog took the form away");
    const auto sprint = screens.send({.target = address, .headers = {{"X-Actio-Parts", "said-planning planning-guidance planning-view"}}});
    require(has(sprint, "id=\"planning-guidance\""), "another sprint kept the old plan");
    *api = {.role = "member"};
    const auto reader = screens.get(address);
    require(!has(reader, "value=\"save\"") && !has(reader, "value=\"advice\"") && has(reader, "value=\"assess\""), "a member can change the plan");
}

void assessesAndSaves(const Client& screens) {
    const std::string target = "/tasks/planning/guidance";
    *api = {};
    const auto page = screens.get(address);
    auto fields = formOf(page);
    *api = {};
    const auto saved = post(screens, target, press(fields, "save"));
    require(saved.status == 200 && api->sent == Json::object({{"input", tidyGuidance(input())}, {"revision", 4}, {"sourceFingerprint", "s1"}}), "the plan was saved wrongly");
    require(has(saved, "支援計画を保存しました。") && has(saved, "name=\"revision\" value=\"5\"") && has(saved, "data-draft=\"\""), "the page does not know the saved plan");
    require(has(saved, "data-screen=\"" + address + "\""), "saving led to another address");

    // A changed plan is not saved before it is assessed, whatever the page still allowed.
    put(fields, "audience", " 別の人 ");
    *api = {};
    const auto early = post(screens, target, press(fields, "save"));
    require(!asked("PUT") && has(early, "<div id=\"guidance-report\" class=\"terpsichore-report\" aria-live=\"polite\"></div>") && has(early, "<button name=\"do\" value=\"save\" class=\"guidance-assessed\" disabled>"), "an unassessed plan was saved");
    require(has(early, "data-draft=\"typed\"") && has(early, "value=\" 別の人 \""), "what was typed can get lost");
    *api = {};
    const auto assessed = post(screens, target, press(formOf(early), "assess"));
    require(api->sent.at("goal").at("audience") == Json("別の人") && has(assessed, "見本の行動") && has(assessed, "name=\"fingerprint\" value=\"s2\""), "the assessment is not of what was typed");
    *api = {.broken = {{"PUT " + support + "/plan", 409}}};
    const auto refused = post(screens, target, press(formOf(assessed), "save"));
    require(refused.status == 409 && has(refused, "断りの &lt;理由&gt;") && has(refused, "value=\" 別の人 \"") && !has(refused, "id=\"guidance-report\""), "a refusal lost the plan or its assessment");

    *api = {};
    const auto advice = post(screens, target, press(formOf(page), "advice"));
    require(has(advice, "&lt;i&gt;判断") && has(advice, "確信度 55%") && !has(advice, "id=\"guidance-form\"") && !has(advice, "id=\"guidance-report\""), "advice replaced the form");
    *api = {};
    const auto shaped = post(screens, target, press(formOf(page), "point-add"));
    require(has(shaped, "name=\"p0.title\"") && !asked("POST") && !asked("PUT"), "a new point was sent somewhere");
    // Without a script the answer is a page of its own.
    *api = {};
    const auto plain = post(screens, target, press(formOf(page), "advice"), "");
    require(has(plain, "バックログとスプリントへ戻る") && has(plain, "id=\"guidance-form\"") && has(plain, "見本の行動") && has(plain, "&lt;i&gt;判断"), "the page without a script misses a part");
}

void handsOver(const Client& screens) {
    const std::string target = "/tasks/planning/guidance/execution", own = "guidance-batch guidance-progress";
    *api = {};
    const auto page = screens.get(address + "&uxProject=At");
    const auto fields = formOf(page, "<form method=\"post\" action=\"/tasks/planning/guidance/execution\"");
    require(has(page, "<button name=\"do\" value=\"preview\" class=\"guidance-assessed\" >") && has(page, "このプロジェクトからの委託はまだありません"), "a saved plan cannot be handed over");
    require(!has(page, ">二 (done)"), "the plan offers a task of another project");
    *api = {.halted = true};
    const auto halted = screens.get(address + "&uxProject=At");
    require(has(halted, "Ccで返事を待って止まっています") && !has(halted, "Ccで作業中"), "a halted batch looks like work under way");
    *api = {.linked = true};
    const auto waiting = screens.get(address + "&uxProject=At");
    require(has(waiting, "Concordia で承認を待っています") && has(waiting, "&lt;i&gt;前の理由") && !has(waiting, "Ccで作業中"), "a batch nobody approved looks like work under way");
    const auto offered = post(screens, target, press(fields, "preview"), own);
    require(has(offered, "name=\"callName\" value=\"concordia\"") && !has(offered, "<select name=\"callName\"") && !has(offered, "テンプレートがありません"), "a worker must be picked before the approval");
    *api = {.saved = false};
    require(has(screens.get(address + "&uxProject=At"), "value=\"preview\" class=\"guidance-assessed\" disabled"), "a plan nobody saved can be handed over");
    *api = {};
    const auto preview = post(screens, target, press(fields, "preview"), own);
    require(has(preview, "委託候補 1 件") && has(preview, "この 1 件の実装をCcへ委託") && has(preview, "&lt;b&gt;一") && !asked("POST"), "the preview is missing");
    auto start = formOf(preview, "<div id=\"guidance-batch\"");
    drop(start, "callName");
    put(start, "callName", "impl");
    *api = {};
    const auto started = post(screens, target, press(start, "start"), own);
    require(api->sent == Json::object({{"projectId", "At"}, {"callName", "impl"}, {"planRevision", 4}, {"sourceFingerprint", "s1"}}), "something else was handed over");
    require(has(started, "Ccで作業中") && has(started, "Actioで未完了: 1 / 1 件") && has(started, "<div id=\"guidance-batch\"></div>"), "a running batch can be sent again");
    *api = {.broken = {{"POST " + support + "/execution", 502}}};
    const auto lost = post(screens, target, press(start, "start"), own);
    require(lost.status == 502 && has(lost, "結果が分かるまで再送はしません") && has(lost, "断りの &lt;理由&gt;") && !has(lost, "value=\"start\""), "a lost answer allows a second batch");
}

// Over a real connection, because the server judges the size of a form before any handler.
void takesLargePlans() {
    auto app = client().app();
    portus::LoopThread loop;
    portus::HttpServer server(loop.loop(), std::move(app.options));
    const auto origin = "http://127.0.0.1:" + std::to_string(server.listen(0));
    const auto assess = [&](std::size_t definitions) {
        auto large = Json::array();
        std::string text;
        for (int i = 0; i < 300; ++i) text += "長い文\n";
        for (std::size_t i = 0; i < definitions; ++i)
            large.push_back(Json::object({{"taskId", "t" + std::to_string(i)}, {"outcome", text}, {"acceptance", Json::array()}, {"outOfScope", Json::array()}}));
        auto fields = opened(input(Json::array(), std::move(large)));
        fields.insert(fields.begin(), {{"return", address}, {"teamId", "t/1"}});
        *api = {};
        return portus::fetch(origin + "/tasks/planning/guidance", {.method = "POST",
            .headers = {{"Content-Type", "application/x-www-form-urlencoded"}, {"Sec-Fetch-Site", "same-origin"}, {"X-Actio-Parts", every}},
            .body = body(press(std::move(fields), "assess"))});
    };
    const auto accepted = assess(300);
    require(accepted.status == 200 && api->sent.at("definitions").items().size() == 300 && accepted.body.contains("見本の行動"), "a plan the API takes cannot be edited");
    const auto refused = assess(360);
    require(refused.status == 413 && !asked("POST") && refused.body.contains("内容が大きすぎるため") && refused.body.contains("t359"), "a plan over the limit of the API was sent, or lost");
    require(assess(900).status == 413 && api->asked.empty(), "a form without a limit");
    server.close();
}

void refusesStrangers(const Client& screens) {
    *api = {};
    for (const char* target : {"/tasks/planning/guidance", "/tasks/planning/guidance/execution"})
        require(post(screens, target, {{"teamId", "t/1"}, {"do", "start"}}, every, "cross-site").status == 403 && api->asked.empty(), "another site's form was accepted");
    require(header(post(client(actio::Access::Anonymous), "/tasks/planning/guidance", {}), "location") == "/login" && api->asked.empty(), "a stranger reached the plan");
    // A member who sends the form anyway gets the stored plan back.
    *api = {.role = "member"};
    const auto page = post(screens, "/tasks/planning/guidance", {{"return", address}, {"teamId", "t/1"}, {"do", "save"}, {"audience", "x"}});
    require(!asked("PUT") && !asked("POST") && has(page, "value=\"人\""), "a member's form was sent on");
    *api = {.role = "member", .broken = {{"GET " + support + "/plan", 403}}};
    require(post(screens, "/tasks/planning/guidance", {{"return", address}, {"teamId", "t/1"}, {"do", "assess"}}).status == 403, "a refusal looks like a success");
}
}

int main() try {
    returnsWhatItShowed();
    readsDefinitions();
    takesConfirmationsBack();
    reshapes();
    Api stand;
    api = &stand;
    const auto screens = client();
    standsInThePlan(screens);
    assessesAndSaves(screens);
    handsOver(screens);
    refusesStrangers(screens);
    takesLargePlans();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
