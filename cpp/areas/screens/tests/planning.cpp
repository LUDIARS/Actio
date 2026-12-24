// Domain: web-frontend
// /tasks/planning over a stand-in API: what each part reads, what each form sends, and what a refusal or a lost answer
// leaves on the page.
#include <algorithm>
#include <cstdio>
#include <exception>
#include <map>
#include "../../platform/tests/harness.hpp"
#include "../screen.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;
using actio::Guard;
using Asked = std::vector<std::string>;

struct Api {
    Asked asked;
    Json sent;
    std::string role = "leader";
    // The answer to anything that is not a GET.
    int status = 200;
    Json body = Json::object({});
    // Answers in place of the usual ones, by path.
    std::map<std::string, Json> other;
    std::map<std::string, int> broken;
};
Api* api = nullptr;

const std::string planning = "/api/teams/t%2F1/planning";
const std::string phase = planning + "/sprints/s1/phase";

Json task(std::string id, std::string title, Json sprint) {
    return Json::object({{"id", id}, {"fingerprint", "f-" + id}, {"title", title}, {"description", "<i>"}, {"requirements", nullptr},
        {"status", "open"}, {"assigneeId", "ai:codex/impl"}, {"executorType", "ai"}, {"aiExecutor", "codex/musa"}, {"estimatedMinutes", 30},
        {"deadline", 1798707600}, {"projectId", "ac"}, {"groupId", nullptr}, {"sprintId", std::move(sprint)}, {"isCriticalPath", false}, {"slackDays", nullptr}});
}

Json phaseView(int revision, Json history = Json::array({})) {
    return Json::object({{"sprint", Json::object({{"id", "s1"}, {"name", "週"}, {"goal", "目標"}, {"startsOn", "2026-12-21"}, {"endsOn", "2026-12-27"},
            {"capacityMinutes", 600}, {"status", "active"}})},
        {"state", Json::object({{"phase", "retrospective"}, {"revision", revision}, {"held", false}, {"sourceFingerprint", "src"}, {"reworkTaskIds", Json::array({})}})},
        {"tasks", Json::array({task("a", "<b>題名</b>", "s1")})}, {"complete", true}, {"retrospective", "学び"}, {"nextSprintId", nullptr}, {"nextPlan", nullptr},
        {"allowedToDecide", true}, {"autonomous", false}, {"history", std::move(history)},
        {"delivery", Json::object({{"status", "delivered"}, {"threadUrl", "https://discord.com.evil.test/channels/1"}, {"lastError", nullptr}})}});
}

Json usual(const portus::RequestContext& request) {
    const auto& path = request.path;
    if (path == "/api/teams") return Json::object({{"teams", Json::array({Json::object({{"id", "t/1"}, {"name", "<開発>"}, {"role", api->role}})})}});
    if (path == "/api/teams/t%2F1/members") return Json::object({{"members", Json::array({Json::object({{"userId", "hito"}, {"kind", "human"}}),
        Json::object({{"userId", "ai:codex/impl"}, {"kind", "ai"}, {"callName", "codex/impl"}})})}});
    if (path == "/api/teams/t%2F1/projects") return Json::object({{"projects", Json::array({Json::object({{"code", "ac"}, {"name", "Actio"}})})}});
    if (path == "/api/tasks") return Json::object({{"current_sprint", nullptr}, {"tasks", Json::array({Json::object({{"id", "b"}})})}});
    if (path == planning) return Json::object({{"tasks", Json::array({task("a", "<b>題名</b>", "s1"), task("b", "未割付の作業", nullptr)})},
        {"groups", Json::array({})}, {"suggestions", Json::array({Json::object({{"ids", Json::array({"a", "b"})}, {"reason", "共通"}})})},
        {"sprints", Json::array({Json::object({{"id", "s1"}, {"name", "週"}, {"status", "active"}, {"revision", 4}, {"startsOn", "2026-12-21"}, {"endsOn", "2026-12-27"},
            {"impact", Json::object({{"state", "within"}, {"overdueTaskIds", Json::array({})}})}})})}});
    if (path == phase) return phaseView(7);
    return Json::object({});
}

void addApi(actio::Area& area) {
    // Other areas own most of these addresses. They only have to exist here; the stand-in answers in front of them.
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE"})
        area.route(method, "/api/teams/{rest:*}", Guard::user(), [](actio::HttpCall&) { return portus::text("", 404); });
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        api->asked.push_back(request.method + ' ' + request.target);
        const auto refusal = Json::object({{"error", "断りの <理由>"}});
        if (const auto at = api->broken.find(request.path); at != api->broken.end()) return portus::json(refusal, at->second);
        if (request.method != "GET") {
            api->sent = Json::parse(request.body);
            return portus::json(api->status < 400 ? api->body : refusal, api->status);
        }
        const auto at = api->other.find(request.path);
        return portus::json(at == api->other.end() ? usual(request) : at->second);
    });
}

Client client(actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "Local user", "", "general", access};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

const std::string page = "/tasks/planning?teamId=t%2F1&sprintId=s1";
const std::string back = "return=%2Ftasks%2Fplanning%3FteamId%3Dt%252F1%26sprintId%3Ds1&teamId=t%2F1";

portus::Reply part(const Client& screens, std::string target, std::string parts) {
    return screens.send({.target = std::move(target), .headers = {{"X-Actio-Parts", std::move(parts)}}});
}
// A form of the page as ui.js sends it. The way back names the open sprint.
portus::Reply form(const Client& screens, std::string_view to, std::string_view fields, std::string parts = "", std::string site = "same-origin") {
    Request request{.method = "POST", .target = "/tasks/planning/" + std::string(to), .body = back + '&' + std::string(fields),
                    .headers = {{"Sec-Fetch-Site", std::move(site)}}};
    if (!parts.empty()) request.headers.push_back({"X-Actio-Parts", std::move(parts)});
    return screens.send(request);
}

bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
Json lastSent() { return api->sent; }
bool changed() { return std::ranges::any_of(api->asked, [](const std::string& one) { return !one.starts_with("GET "); }); }

// The value of a hidden field.
std::string valueOf(const portus::Reply& reply, std::string_view name) {
    const auto start = "name=\"" + std::string(name) + "\" value=\"";
    const auto at = reply.body.find(start);
    if (at == std::string::npos) return {};
    return reply.body.substr(at + start.size(), reply.body.find('"', at + start.size()) - at - start.size());
}

void showsThePage(const Client& screens) {
    *api = {};
    const auto all = screens.get(page + "&view=all");
    require(all.status == 200 && has(all, "&lt;開発&gt;") && has(all, "&lt;b&gt;題名&lt;/b&gt;") && !has(all, "<b>題名") && !has(all, "<i>"),
            "a name became markup");
    require(has(all, "期限: 2026/12/31 18:00:00"), "a deadline is not in Japan time");
    require(has(all, "責任者: AI (codex/impl)") && has(all, "codex/musa · 未割付の作業（未着手）"), "a responsible AI or MUSA is missing");
    require(!has(all, "evil.test\"") && has(all, "Ccの会話リンクを確認できません"), "a link to another site was offered");
    // Without `view`, only the current sprint and the unassigned ones.
    *api = {};
    const auto table = part(screens, page, "planning-table");
    require(has(table, "planning-task-b") && !has(table, "planning-task-a"), "the current view shows other tasks");
    require(api->asked == Asked{"GET /api/teams", "GET /api/tasks?team_id=t%2F1&view=current_sprint", "GET /api/teams/t%2F1/projects", "GET " + planning},
            "the table read more than it shows");
    *api = {};
    const auto ai = part(screens, page, "planning-ai task-ai-members");
    require(has(ai, "id=\"task-ai-members\"") && std::ranges::find(api->asked, "GET " + planning) == api->asked.end(), "the AI members read the backlog");
    // Pf answers over the network, so opening the page never waits for it.
    *api = {};
    screens.get(page);
    require(std::ranges::none_of(api->asked, [](const std::string& one) { return one.contains("praeforma"); }), "opening the page asked Pf");
    require(has(part(screens, page + "&notice=%3Cb%3E", "planning-phase"), "id=\"planning-phase\"")
            && !has(part(screens, page + "&notice=%3Cb%3E", "planning-phase"), "phase-notice"), "an address put its own words on the page");
}

void showsOnlyWhatOneMaySee(const Client& screens) {
    *api = {.role = "member"};
    const auto member = screens.get(page + "&view=all");
    require(has(member, "planning-task-a"), "a member does not see the backlog");
    for (const char* form : {"planning/tasks\"", "planning/groups\"", "planning/order\"", "planning/assign\"", "planning/adjust\"", "planning/sprints\"", "praeforma", "ai-members\""})
        require(!has(member, form), form);
    // Another team: no name of it, and nothing is asked about it.
    *api = {};
    const auto other = screens.get("/tasks/planning?teamId=other&sprintId=s1");
    require(api->asked == Asked{"GET /api/teams"} && !has(other, "planning-table"), "another team was read");
    *api = {.broken = {{planning, 500}}};
    const auto lost = screens.get(page);
    require(lost.status == 500 && has(lost, "断りの &lt;理由&gt;") && !has(lost, "planning-assign"), "a failed reading left half a page");
    *api = {};
    require(header(client(actio::Access::Anonymous).get(page), "location") == "/login" && api->asked.empty(), "a stranger saw the page");
    for (const char* site : {"cross-site", "same-site", "none"})
        for (const char* to : {"tasks", "groups", "ungroup", "order", "assign", "sprints", "adjust", "phase", "ai-members", "ai-members/remove",
                               "praeforma/spec", "praeforma/implementation", "praeforma/revision"})
            require(form(screens, to, "do=decide", "", site).status == 403 && api->asked.empty(), "another site's form was accepted");
}

void changesTheBacklog(const Client& screens) {
    *api = {};
    const std::string fields = "title=%3Cx%3E&description=a&assigneeId=hito&deadline=2026-12-31T18%3A00&estimatedMinutes=45&executorType=ai&aiExecutor=+codex+&projectId=ac";
    require(header(form(screens, "tasks", fields), "location") == page, "a new task did not lead back");
    require(lastSent() == Json::object({{"teamId", "t/1"}, {"lane", "backlog"}, {"title", "<x>"}, {"description", "a"}, {"assigneeId", "hito"},
        {"deadline", "2026-12-31T09:00:00.000Z"}, {"estimatedMinutes", 45}, {"executorType", "ai"}, {"aiExecutor", "codex"}, {"projectId", "ac"}}),
        "a new task was sent differently");
    form(screens, "tasks", "title=x&assigneeId=ai%3Afable&executorType=human");
    require(!lastSent().find("executorType"), "an AI member's task named another worker");
    *api = {.status = 400};
    const auto refused = form(screens, "tasks", fields, "planning-new-task planning-table");
    require(refused.status == 400 && has(refused, "断りの &lt;理由&gt;") && has(refused, "value=\"&lt;x&gt;\"") && has(refused, "value=\"2026-12-31T18:00\"")
            && !has(refused, "planning-task-b"), "a refused task lost what was typed, or replaced another part");

    *api = {};
    const auto picked = form(screens, "groups", "pick=1&name=n", "planning-table planning-group-form");
    require(!changed() && has(picked, "value=\"f-b b\" aria-label=\"未割付の作業を選択\" checked"), "a suggestion did not tick its tasks");
    require(form(screens, "groups", "task=f-a+a&name=n&reason=r").status == 400 && !changed(), "one task became a group");
    form(screens, "groups", "task=f-a+a&task=f-b+b&name=n&reason=r");
    require(api->asked.back() == "POST " + planning + "/groups" && lastSent() == Json::object({{"name", "n"}, {"reason", "r"}, {"tasks", Json::array({
        Json::object({{"id", "a"}, {"fingerprint", "f-a"}}), Json::object({{"id", "b"}, {"fingerprint", "f-b"}})})}}), "a group was sent differently");
    form(screens, "ungroup", "group=g%2F1");
    require(api->asked.back() == "DELETE " + planning + "/groups/g%2F1", "another group was dissolved");
    form(screens, "order", "up=b");
    require(api->asked.back() == "PUT " + planning + "/order" && lastSent() == Json::object({{"taskIds", Json::array({"b", "a"})}}), "the order was sent differently");
    *api = {};
    form(screens, "order", "up=a");
    require(!changed(), "the first task moved");
    form(screens, "assign", "sprintId=s1&revision=4&reason=r&assign=b");
    require(api->asked.back() == "PATCH " + planning + "/sprints/s1" && lastSent() == Json::object({{"action", "assign"}, {"taskId", "b"}, {"reason", "r"}, {"revision", 4}}),
            "an assignment was sent differently");
    form(screens, "assign", "sprintId=s1&revision=4&reason=r&remove=a");
    require(lastSent().at("action") == Json("remove") && lastSent().at("taskId") == Json("a"), "a removal was sent differently");
    form(screens, "adjust", "sprintId=s1&revision=4&change=extend&reason=r&endsOn=2026-12-29&goal=g&startsOn=2026-12-01&capacityMinutes=1");
    require(lastSent() == Json::object({{"action", "extend"}, {"revision", 4}, {"reason", "r"}, {"endsOn", "2026-12-29"}}), "an extension sent hidden fields");
    form(screens, "ai-members", "callName=+codex%2Fmusa+");
    require(api->asked.back() == "PUT /api/teams/t%2F1/ai-members/codex%2Fmusa", "an AI member was sent differently");
}

// The heart of this screen: one decision is recorded once, whatever happens to its answer.
void decidesOnce(const Client& screens) {
    *api = {};
    const auto first = part(screens, page, "planning-phase");
    const auto number = valueOf(first, "once"), mark = valueOf(first, "notesMark");
    require(number.size() == 36 && valueOf(first, "expectedRevision") == "7" && !mark.empty() && !has(first, "data-held >"), "the form has no number");
    require(has(first, "data-resend=\"decision:actio-local:t/1:s1\""), "another person or sprint would share a kept decision");
    const auto notes = "&notesMark=" + mark + "&retrospective=%E5%AD%A6%E3%81%B3&nextSprintId=";
    const auto choice = "sprintId=s1&expectedRevision=7&sourceFingerprint=src&once=" + number + "&decision=reject&reason=+a%0D%0Ab+&picks=1&target=a";
    const auto expected = Json::object({{"action", "reject"}, {"reason", "a\nb"}, {"eventId", number}, {"expectedRevision", 7}, {"sourceFingerprint", "src"},
                                        {"taskIds", Json::array({"a"})}});
    // Recorded.
    require(header(form(screens, "phase", choice + notes + "&do=decide"), "location") == page + "&notice=decided" && lastSent() == expected,
            "a decision was sent differently");
    // No clear answer: the form is locked with the same number and content, and sends exactly that again.
    *api = {.status = 502};
    const auto held = form(screens, "phase", choice + notes + "&do=decide", "planning-phase planning-table");
    require(held.status == 502 && has(held, "data-held") && valueOf(held, "once") == number && valueOf(held, "decision") == "reject" && !has(held, "planning-task-b"),
            "an unclear answer did not keep the decision");
    *api = {};
    form(screens, "phase", choice + "&held=1&do=decide");
    require(lastSent() == expected, "sending again changed the decision");
    // Looking again while it is open: still open, unless the history already has it.
    *api = {};
    require(valueOf(form(screens, "phase", choice + "&held=1&do=refresh", "planning-phase"), "once") == number && !changed(), "looking again dropped the decision");
    api->other[phase] = phaseView(8, Json::array({Json::object({{"eventId", "ui:" + number}, {"action", "reject"}, {"phase", "implementation"}, {"revision", 8}, {"actorId", "p"}})}));
    const auto found = form(screens, "phase", choice + "&held=1&do=refresh", "planning-phase");
    require(has(found, "送信した判断の記録を確認しました") && valueOf(found, "once") != number && !has(found, "data-held >"), "a recorded decision stayed open");
    // Refused: nothing was recorded, so the next one is a new decision. What was typed stays.
    *api = {.status = 409};
    const auto refused = form(screens, "phase", choice + notes + "&do=decide", "planning-phase");
    require(refused.status == 409 && valueOf(refused, "once") != number && !has(refused, "data-held >") && has(refused, " a\nb </textarea>")
            && has(refused, "断りの &lt;理由&gt;"), "a refused decision kept its number or lost its reason");
    // The state cannot be read either: the open decision is still there.
    *api = {.broken = {{phase, 500}}};
    require(valueOf(form(screens, "phase", choice + "&held=1&do=refresh", "planning-phase"), "once") == number, "an unreadable state dropped the decision");
}

void guardsADecision(const Client& screens) {
    *api = {};
    const auto mark = valueOf(part(screens, page, "planning-phase"), "notesMark");
    const auto refuses = [&](const std::string& fields, std::string_view why) {
        *api = {};
        const auto answer = form(screens, "phase", "sprintId=s1&expectedRevision=7&sourceFingerprint=src&once=n&do=decide&" + fields, "planning-phase");
        require(answer.status == 400 && has(answer, why) && !changed(), std::string(why).c_str());
        return answer;
    };
    refuses("reason=r", "判断を選択してください。");
    refuses("decision=hold&reason=+", "判断の理由を入力してください。");
    refuses("decision=reject&reason=r&picks=1", "未達の対象を 1 件以上選んでください。");
    const auto dirty = refuses("decision=approve&reason=r&retrospective=%3Cnew%3E&notesMark=" + mark, "未保存の内容があります。");
    require(has(dirty, "&lt;new&gt;</textarea>") && has(dirty, "data-draft=\"typed\""), "unsaved notes were lost");
    // Notes: a reason is needed, line breaks are LF, and an empty choice is null.
    *api = {};
    const std::string fields = "sprintId=s1&expectedRevision=7&sourceFingerprint=src&do=context&retrospective=a%0D%0Ab&nextSprintId=&notesMark=" + mark;
    require(form(screens, "phase", fields).status == 400 && !changed(), "notes were saved without a reason");
    require(header(form(screens, "phase", fields + "&notesReason=r"), "location") == page + "&notice=context" && lastSent() == Json::object({{"expectedRevision", 7},
        {"sourceFingerprint", "src"}, {"retrospective", "a\nb"}, {"nextSprintId", nullptr}, {"reason", "r"}}), "notes were sent differently");
    // Who may not decide sees no decision at all.
    auto view = phaseView(7);
    view.set("allowedToDecide", false);
    *api = {.other = {{phase, view}}};
    const auto reader = part(screens, page, "planning-phase");
    require(!has(reader, "value=\"decide\"") && !has(reader, "value=\"context\"") && has(reader, "Cernereアカウントでログイン"), "a reader was offered a decision");
}

void worksWithPf(const Client& screens) {
    const auto pf = planning + "/praeforma/projects";
    *api = {};
    api->other[pf + "/p%2F1/implementation"] = Json::object({{"canConfirm", false}, {"items", Json::array({Json::object({{"kind", "spec"}, {"id", "i/1"},
        {"title", "<仕様>"}, {"state", "awaiting_confirmation"}, {"fingerprint", "fp"}, {"tasks", Json::array({})}, {"confirmation", nullptr}})})}});
    const auto shown = part(screens, page + "&pfProject=p%2F1&pfItem=spec%2Fi%2F1", "pf-implementation");
    require(has(shown, "&lt;仕様&gt;") && has(shown, "<option value=\"confirm\"  disabled>") && has(shown, "チームリーダーとしてログイン"), "a person who may not confirm was offered it");
    form(screens, "praeforma/implementation", "pfProject=p%2F1&pfItem=spec%2Fi%2F1&fingerprint=fp&work=link&taskId=a&note=n&title=x");
    require(api->asked.back() == "POST " + pf + "/p%2F1/implementation/spec/i%2F1" && lastSent() == Json::object({{"action", "link"}, {"note", "n"}, {"fingerprint", "fp"}, {"taskId", "a"}}),
            "a link was sent differently");
    form(screens, "praeforma/spec", "pfProject=p%2F1&pfSpec=s%2F1&fingerprint=fp&existingFingerprint=&reviewNote=n&assigneeId=hito&deadline=2026-12-31T18%3A00&estimatedMinutes=5");
    require(api->asked.back() == "POST " + pf + "/p%2F1/specs/s%2F1/backlog" && lastSent() == Json::object({{"fingerprint", "fp"}, {"assigneeId", "hito"},
        {"existingFingerprint", nullptr}, {"deadline", "2026-12-31T09:00:00.000Z"}, {"estimatedMinutes", 5}, {"reviewNote", "n"}}), "a spec was sent differently");
    *api = {.body = Json::object({{"created", true}, {"writeback", Json::object({{"state", "failed"}})}})};
    require(header(form(screens, "praeforma/revision", "pfProject=p%2F1&pfStatus=open&pfRemark=r1&note=n&assigneeId=hito&deadline=2026-12-31T18%3A00&estimatedMinutes=5"), "location")
            .ends_with("&notice=remark-created-failed"), "a failed write to Pf was not told");
}
}

int main() try {
    Api state;
    api = &state;
    const auto screens = client();
    showsThePage(screens);
    showsOnlyWhatOneMaySee(screens);
    changesTheBacklog(screens);
    decidesOnce(screens);
    guardsADecision(screens);
    worksWithPf(screens);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
