// Domain: web-frontend
// /tasks/planning: the order of the parts, the backlog table, and the forms that change the backlog itself.
#include "planning.hpp"
#include <chrono>
#include <format>
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens {
using portus::Json;
namespace {
constexpr const char* path = "/tasks/planning";
// What a change of the backlog makes out of date. The phase panel keeps its own version until it is asked again.
constexpr std::string_view changed = "planning-musa planning-guidance planning-view planning-sprint planning-table";

std::string queryOf(const std::string& address) {
    const auto at = address.find('?');
    return at == std::string::npos ? std::string() : address.substr(at + 1);
}

const Json& find(const Json& rows, std::string_view key, const Json& value) {
    static const Json none;
    for (const auto& row : rows.items()) if (row.at(key) == value) return row;
    return none;
}

// As the browser wrote it in Japan: 2026/12/24 18:00:00.
std::string dueText(const Json& seconds) {
    if (seconds.as_number() == 0) return "未設定";
    const std::chrono::sys_seconds local{std::chrono::seconds(static_cast<std::int64_t>(seconds.as_number()) + 9 * 60 * 60)};
    const auto day = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss time{local - day};
    return std::format("{}/{}/{} {}:{:02}:{:02}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
                       time.hours().count(), time.minutes().count(), time.seconds().count());
}

bool closed(const Json& task) { return task.at("status") == Json("done") || task.at("status") == Json("cancelled"); }

// MUSA as a whole word in names such as "codex/musa" and "musa-2".
bool worksAsMusa(const Json& task) {
    if (task.at("executorType") != Json("ai")) return false;
    const auto name = portus::to_lower(task.at("aiExecutor").as_string());
    for (auto at = name.find("musa"); at != std::string::npos; at = name.find("musa", at + 1)) {
        const bool starts = at == 0 || std::string_view("/:@").contains(name[at - 1]);
        const bool ends = at + 4 == name.size() || std::string_view("-/:@").contains(name[at + 4]);
        if (starts && ends) return true;
    }
    return false;
}

Html musaPart(Planning& plan) {
    static constexpr std::array<Choice, 5> states{{{"open", "未着手"}, {"in_progress", "進行中"}, {"blocked", "保留"},
                                                   {"done", "完了"}, {"cancelled", "中止"}}};
    Html rows;
    for (const auto* task : plan.visibleTasks()) {
        if (!worksAsMusa(*task)) continue;
        const auto& status = task->at("status").as_string();
        const auto label = labelOf(states, status);
        rows += html("<li>{} · {}（{}）</li>", task->at("aiExecutor").as_string(), task->at("title").as_string(),
                     label.empty() ? std::string_view(status) : label);
    }
    return html(R"(<div id="planning-musa"><section class="card" aria-label="MUSA の担当タスク"><h2>MUSA の担当タスク</h2>{}</section></div>)",
        rows.empty() ? html("<p>表示範囲に MUSA の担当が登録されたタスクはありません。</p>") : html("<ul>{}</ul>", rows));
}

Html teamPart(Planning& plan) {
    auto choices = optionRow("", "チームを選択", plan.team);
    for (const auto& team : plan.teams().items())
        choices += optionRow(team.at("id").as_string(), textOr(team.at("name"), team.at("id").as_string()), plan.team);
    // Another team is another page, so the browser loads all of it.
    return html(R"(<p><a href="/tasks/chat?teamId={}">チャット受付・議論参加・会話ログ</a></p>
<form action="/tasks/planning"><label>チーム<select id="planning-team" name="teamId" data-auto>{}</select></label><noscript><button>表示</button></noscript></form>{})",
        plan.team, choices, !plan.teams().items().empty() || !plan.error.empty() ? Html()
            : html("<p>所属チームがありません。チーム同期とメンバー登録を確認してください。</p>"));
}

Html newTaskPart(Planning& plan) {
    const auto typed = [&](std::string_view name) { return plan.typed("task", name); };
    auto projects = optionRow("", "なし", typed("projectId"));
    for (const auto& project : plan.projects().items()) {
        const auto& code = project.at("code").as_string();
        projects += optionRow(code, project.at("name").as_string() + " (" + code + ")", typed("projectId"));
    }
    const auto executor = plan.typed("task", "executorType", "human");
    return html(R"html(<div id="planning-new-task"><details id="new-task" {}><summary>バックログを追加</summary>
<form class="planning-form new-task" method="post" action="/tasks/planning/tasks" data-draft data-swap="planning-new-task {}">{}
<label>タイトル<input name="title" required value="{}"></label><label>内容<textarea name="description">
{}</textarea></label>
<label>担当者<select name="assigneeId" required>{}</select></label>
<label>締め切り<input name="deadline" type="datetime-local" required value="{}"></label><label>見積工数（分）<input name="estimatedMinutes" type="number" min="1" required value="{}"></label>
<p class="with-ai-assignee">担当者が AI メンバーのため、作業者はその AI になります。</p>
<label class="without-ai-assignee">作業者<select name="executorType">{}{}</select></label>
<label class="without-ai-assignee only-ai-executor">AI 実行者（任意）<input name="aiExecutor" placeholder="例: codex/impl-from-design" value="{}"></label>
<label>プロジェクト（任意）<select name="projectId">{}</select></label>
<p>AI が作業するタスクでも、担当者は結果を確認する責任者です。</p>{}
<button>追加</button></form></details></div>)html", open(plan.refused("task")), changed, planningFields(plan),
        typed("title"), typed("description"), assigneeOptions(plan, "task-ai-members", typed("assigneeId")), typed("deadline"),
        typed("estimatedMinutes"), optionRow("human", "人間", executor), optionRow("ai", "AI", executor), typed("aiExecutor"),
        projects, plan.slot("task"));
}

Html viewPart(Planning& plan) {
    const auto& sprint = plan.current().at("current_sprint");
    Html said;
    if (!plan.all) said = sprint.is_null()
        ? html(R"(<p role="status">進行中のスプリントがありません。未割付のバックログだけを表示しています。</p>)")
        : html(R"(<p role="status">進行中のスプリント: {}（{} ～ {}）と未割付のバックログを表示しています。</p>)",
            sprint.at("name").as_string(), sprint.at("startsOn").as_string(), sprint.at("endsOn").as_string());
    auto sprints = optionRow("", "全体バックログ", plan.sprint);
    for (const auto& row : plan.data().at("sprints").items())
        sprints += optionRow(row.at("id").as_string(), row.at("name").as_string() + " (" + row.at("status").as_string() + ")", plan.sprint);
    const bool lost = !plan.sprint.empty() && plan.sprintRow().is_null();
    if (lost) sprints += html(R"(<option value="{}" selected hidden></option>)", plan.sprint);
    return html(R"(<div id="planning-view"><form action="/tasks/planning" data-swap="said-planning planning-musa planning-view planning-table">
<input type="hidden" name="teamId" value="{}"><input type="hidden" name="sprintId" value="{}">
<label>表示<select id="planning-view-choice" name="view" data-auto>{}{}</select></label><noscript><button>表示</button></noscript></form>
{}<form action="/tasks/planning" data-swap="said-planning planning-guidance planning-view planning-phase planning-sprint planning-reason planning-table">
<input type="hidden" name="teamId" value="{}"><input type="hidden" name="view" value="{}">
<label>スプリント<select id="planning-sprint-choice" name="sprintId" data-auto>{}</select></label><noscript><button>表示</button></noscript></form>{}</div>)",
        plan.team, plan.sprint, optionRow("current", "現在のスプリントとバックログ", plan.all ? "all" : "current"),
        optionRow("all", "すべて", plan.all ? "all" : "current"), said, plan.team, plan.all ? "all" : "", sprints,
        lost ? html(R"(<p role="alert">リンク先のスプリントがこのチームに見つかりません。チームとスプリントを選び直してください。</p>)") : Html());
}

Html groupPart(Planning& plan) {
    if (!plan.canEdit()) return html(R"(<div id="planning-group-form"></div>)");
    const auto& tasks = plan.data().at("tasks");
    Html suggestions;
    std::size_t index = 0;
    for (const auto& suggestion : plan.data().at("suggestions").items()) {
        std::string titles;
        for (const auto& id : suggestion.at("ids").items())
            titles += (titles.empty() ? "" : " ／ ") + find(tasks, "id", id).at("title").as_string();
        suggestions += html(R"(<p>{} — {} <button class="small" name="pick" value="{}" formnovalidate>候補を選択</button></p>)",
            titles, suggestion.at("reason").as_string(), ++index);
    }
    return html(R"(<div id="planning-group-form"><form id="planning-group" class="planning-form" method="post" action="/tasks/planning/groups" data-draft data-swap="said-planning planning-group-form {}">{}
<button class="enter-key" tabindex="-1" aria-hidden="true">選択した項目をまとめる</button><h2>同系統をまとめる</h2><p>タスク本文・担当・状態を保ったまま、選択した項目をまとめます。</p>{}
<label>まとめる名前<input name="name" required value="{}"></label><label>理由<input name="reason" required value="{}"></label>
<button>選択した項目をまとめる</button></form></div>)",
        changed, planningFields(plan), suggestions, plan.typed("planning", "name"), plan.typed("planning", "reason"));
}

// The reason stays typed while tasks are assigned one after another, so it is a part of its own.
Html reasonPart(Planning& plan) {
    const auto& sprint = plan.sprintRow();
    if (!plan.canEdit() || sprint.is_null() || sprint.at("status") == Json("closed")) return html(R"(<div id="planning-reason"></div>)");
    // The first button is the one Enter presses. It is off, so Enter never moves the first task.
    return html(R"(<div id="planning-reason"><form id="planning-assign" method="post" action="/tasks/planning/assign" data-swap="said-planning {}">{}
<button disabled hidden></button><label>割付・差し込み・取り外しの理由<input name="reason" required value="{}"></label></form></div>)",
        changed, sprintFields(plan), plan.typed("planning", "reason"));
}

Html executorText(const Json& task) {
    if (task.at("executorType") != Json("ai")) return html("人間");
    const auto& executor = task.at("aiExecutor").as_string();
    return executor.empty() ? html("AI (未割り当て)") : html("AI: {}", executor);
}

Html criticalPathText(const Json& task) {
    if (task.at("criticalPathError") == Json("cycle")) return html("依存が循環しています");
    if (task.at("isCriticalPath").as_bool() || task.at("isCriticalPath").as_number() != 0) return html("★ クリティカルパス");
    return task.at("slackDays").is_null() ? html("—") : html("余裕 {} 日", task.at("slackDays").dump());
}

Html rowButtons(Planning& plan, const Json& task, bool first) {
    if (!plan.canEdit()) return {};
    Html buttons;
    const auto& id = task.at("id").as_string();
    if (plan.all && !first)
        buttons += html(R"(<button class="small" form="planning-order" name="up" value="{}" aria-label="{}を上へ">↑</button>)", id, task.at("title").as_string());
    const auto& sprint = plan.sprintRow();
    if (sprint.is_null() || sprint.at("status") == Json("closed")) return buttons;
    const auto& at = task.at("sprintId").as_string();
    if (at.empty())
        buttons += html(R"(<button class="small" form="planning-assign" name="assign" value="{}" {}>{}</button>)", id, disabled(closed(task)),
            sprint.at("status") == Json("active") ? "差し込む" : "割り付ける");
    else if (at == plan.sprint)
        buttons += html(R"(<button class="small" form="planning-assign" name="remove" value="{}">バックログへ戻す</button>)", id);
    return buttons;
}

Html tablePart(Planning& plan) {
    const auto& data = plan.data();
    const auto tasks = plan.visibleTasks();
    std::vector<std::string> picked;
    if (const auto pick = portus::js_number(plan.screen.field("pick")); pick && *pick >= 1) {
        const auto& suggestions = data.at("suggestions").items();
        if (*pick <= static_cast<double>(suggestions.size()))
            for (const auto& id : suggestions[static_cast<std::size_t>(*pick) - 1].at("ids").items()) picked.push_back(id.as_string());
    }
    Html rows;
    for (const auto* task : tasks) {
        const auto& id = task->at("id").as_string();
        const auto& title = task->at("title").as_string();
        const auto& assignee = task->at("assigneeId").as_string();
        const auto& project = find(plan.projects(), "code", task->at("projectId")).at("name").as_string();
        const auto badge = assignee.starts_with("ai:") && assignee.size() > 3
            ? html(R"( <span class="ai-assignee-badge" title="責任者は AI メンバーです">責任者: AI ({})</span>)", assignee.substr(3)) : Html();
        const auto detail = html(R"(<details id="planning-task-{}"><summary>{}</summary><pre>{}</pre><pre>{}</pre><p>期限: {}</p></details>)",
            id, title, task->at("description").as_string(), task->at("requirements").as_string(), dueText(task->at("deadline")));
        rows += html(R"(<tr class="{}"><td><input type="checkbox" form="planning-group" name="task" value="{} {}" aria-label="{}を選択" {}></td>
<td>{}</td><td>{}</td><td>{}</td><td>{}{} / {} 分</td><td>{}</td><td>{}</td><td>{}</td><td>{}</td><td>{}</td></tr>)",
            !plan.sprint.empty() && task->at("sprintId") == Json(plan.sprint) ? "planning-assigned" : "",
            task->at("fingerprint").as_string(), id, title, checked(std::ranges::find(picked, id) != picked.end()), detail,
            textOr(find(data.at("groups"), "id", task->at("groupId")).at("name"), "—"), task->at("status").as_string(), assignee, badge,
            textOr(task->at("estimatedMinutes"), "?"), executorText(*task), criticalPathText(*task),
            project.empty() ? textOr(task->at("projectId"), "—") : project,
            textOr(find(data.at("sprints"), "id", task->at("sprintId")).at("name"), "未割付"), rowButtons(plan, *task, task == tasks.front()));
    }
    Html after;
    if (tasks.empty()) after = html("<p>{}</p>", !plan.all && !data.at("tasks").items().empty()
        ? "現在のスプリントと未割付のバックログに該当するタスクはありません。"
        : "バックログは空です。手動追加または Pf 仕様の精査から登録できます。");
    if (plan.canEdit()) {
        const auto& sprint = plan.sprintRow();
        if (!sprint.is_null()) after += html(R"(<input type="hidden" form="planning-assign" name="revision" value="{}">)", sprint.at("revision").dump());
        after += html(R"(<form id="planning-order" method="post" action="/tasks/planning/order" data-swap="said-planning {}">{}</form>)", changed, planningFields(plan));
        for (const auto& group : data.at("groups").items())
            after += html(R"(<form class="planning-group-row" method="post" action="/tasks/planning/ungroup" data-swap="said-planning planning-group-form {}">{}{} — {} <button class="small" name="group" value="{}">まとまりを解除</button></form>)",
                changed, planningFields(plan), group.at("name").as_string(), group.at("reason").as_string(), group.at("id").as_string());
    }
    return html(R"(<div id="planning-table"><div class="planning-table"><table><thead><tr><th>選択</th><th>タスク</th><th>まとまり</th><th>状態</th><th>担当・見積</th><th>作業者</th><th>クリティカルパス</th><th>プロジェクト</th><th>スプリント</th><th>操作</th></tr></thead><tbody>
{}</tbody></table></div>{}</div>)", rows, after);
}

portus::Reply addTask(Screen& screen) {
    Planning plan(screen);
    const auto assignee = screen.field("assigneeId"), executor = screen.field("aiExecutor"), project = screen.field("projectId");
    auto input = Json::object({{"teamId", plan.team}, {"lane", "backlog"}, {"title", screen.field("title")},
        {"description", screen.field("description")}, {"assigneeId", assignee}, {"deadline", instantOf(screen.field("deadline"))},
        {"estimatedMinutes", numberOf(screen.field("estimatedMinutes"))}});
    // The server gives an AI member's task to that AI, so the form's own choice of a worker is left out.
    if (!assignee.starts_with("ai:")) {
        const bool byAi = screen.field("executorType") == "ai";
        input.set("executorType", byAi ? "ai" : "human");
        if (const auto name = portus::trim(executor); byAi && !name.empty()) input.set("aiExecutor", name);
    }
    if (!project.empty()) input.set("projectId", project);
    return finishPlanning(plan, "task", "planning-new-task", screen.send("POST", "/api/tasks", input));
}

portus::Reply groupTasks(Screen& screen) {
    Planning plan(screen);
    if (plan.has("pick")) {
        // Ticks the suggested rows. What was typed stays.
        plan.refuse("planning", "", 200);
        plan.only({"planning-table"});
        return showPlanning(plan);
    }
    auto tasks = Json::array();
    for (const auto& one : plan.sent("task")) {
        const auto cut = one.find(' ');
        if (cut != std::string::npos) tasks.push_back(Json::object({{"id", one.substr(cut + 1)}, {"fingerprint", one.substr(0, cut)}}));
    }
    if (tasks.items().size() < 2) return finishPlanning(plan, "planning", "said-planning", {{}, "まとめる項目を 2 件以上選んでください", 400});
    return finishPlanning(plan, "planning", "said-planning", screen.send("POST", plan.api("/groups"),
        Json::object({{"name", screen.field("name")}, {"reason", screen.field("reason")}, {"tasks", tasks}})));
}

portus::Reply moveUp(Screen& screen) {
    Planning plan(screen);
    auto ids = std::vector<Json>();
    for (const auto& task : plan.data().at("tasks").items()) ids.push_back(task.at("id"));
    if (!plan.error.empty()) return finishPlanning(plan, "planning", "said-planning", {{}, plan.error, plan.status});
    const auto at = std::ranges::find(ids, Json(screen.field("up")));
    if (at == ids.end() || at == ids.begin()) return finishPlanning(plan, "planning", "said-planning", {});
    std::iter_swap(at - 1, at);
    return finishPlanning(plan, "planning", "said-planning", screen.send("PUT", plan.api("/order"), Json::object({{"taskIds", Json(std::move(ids))}})));
}

portus::Reply assign(Screen& screen) {
    Planning plan(screen);
    const bool removes = plan.has("remove");
    return finishPlanning(plan, "planning", "said-planning", screen.send("PATCH", plan.api("/sprints/") + portus::percent_encode_component(plan.sprint),
        Json::object({{"action", removes ? "remove" : "assign"}, {"taskId", screen.field(removes ? "remove" : "assign")},
                      {"reason", screen.field("reason")}, {"revision", numberOf(screen.field("revision"))}})));
}
}

// ---- What the parts share ----

Planning::Planning(Screen& from)
    : screen(from), fields_(portus::parse_query_string(from.call.request.method == "POST" ? from.call.request.body : from.call.request.raw_query)) {
    const bool form = has("return");
    const auto query = form ? portus::parse_query_string(queryOf(screen.returnTo(path))) : fields_;
    const auto either = [&](std::string_view name, std::string_view older) {
        const auto& value = form && fields_.find(name) ? fields_.at(name) : query.at(name);
        const auto& text = value.is_null() ? query.at(older).as_string() : value.as_string();
        return portus::utf8_valid(text) && !text.contains('\0') ? text : std::string();
    };
    // Links written before the names were settled say team and sprint.
    team = either("teamId", "team");
    sprint = team.empty() ? std::string() : either("sprintId", "sprint");
    all = query.at("view") == Json("all");
}

std::string Planning::address() const {
    std::string at = path;
    at = withQuery(at, "teamId", team);
    at = withQuery(at, "sprintId", sprint);
    return withQuery(at, "view", all ? "all" : "");
}

std::string Planning::teamApi(std::string_view rest) const { return "/api/teams/" + portus::percent_encode_component(team) + std::string(rest); }
std::string Planning::api(std::string_view rest) const { return teamApi("/planning" + std::string(rest)); }

const Json& Planning::read(std::optional<Json>& kept, const std::string& target) {
    if (!kept) {
        auto answer = screen.get(target);
        if (!answer.error.empty() && error.empty()) {
            error = answer.error;
            status = answer.status;
        }
        kept = answer.error.empty() ? std::move(answer.body) : Json();
    }
    return *kept;
}

const Json& Planning::teams() { return read(teams_, "/api/teams").at("teams"); }
const Json& Planning::data() { return read(data_, api()); }
const Json& Planning::members() { return read(members_, teamApi("/members")).at("members"); }
const Json& Planning::projects() { return read(projects_, teamApi("/projects")).at("projects"); }
const Json& Planning::current() {
    return read(current_, "/api/tasks?team_id=" + portus::percent_encode_component(team) + "&view=current_sprint");
}

std::vector<const Json*> Planning::visibleTasks() {
    std::vector<std::string_view> ids;
    if (!all) for (const auto& task : current().at("tasks").items()) ids.push_back(task.at("id").as_string());
    std::ranges::sort(ids);
    std::vector<const Json*> shown;
    for (const auto& task : data().at("tasks").items())
        if (all || std::ranges::binary_search(ids, std::string_view(task.at("id").as_string()))) shown.push_back(&task);
    return shown;
}

const Json& Planning::sprintRow() { return find(data().at("sprints"), "id", Json(sprint)); }

bool Planning::canEdit() {
    const auto& role = find(teams(), "id", Json(team)).at("role");
    return role == Json("leader") || role == Json("admin");
}

bool Planning::wants(std::initializer_list<std::string_view> parts) const {
    return std::ranges::any_of(parts, [&](std::string_view part) {
        return screen.wants(part) && (!only_ || std::ranges::find(*only_, part) != only_->end());
    });
}

void Planning::only(std::vector<std::string> parts) {
    if (!screen.call.request.headers.get("x-actio-parts").empty()) only_ = std::move(parts);
}

std::vector<std::string> Planning::sent(std::string_view name) const {
    std::vector<std::string> values;
    for (const auto& pair : portus::split(screen.call.request.body, '&')) {
        const auto cut = pair.find('=');
        if (cut == std::string::npos || portus::percent_decode_form(std::string_view(pair).substr(0, cut)) != name) continue;
        auto value = portus::percent_decode_form(std::string_view(pair).substr(cut + 1));
        if (portus::utf8_valid(value)) values.push_back(std::move(value));
    }
    return values;
}

void Planning::refuse(std::string form, std::string reason, int code) {
    refused_ = std::move(form);
    reason_ = std::move(reason);
    status = code;
}

std::string Planning::typed(std::string_view form, std::string_view name, std::string_view usual) const {
    return refused_ == form && has(name) ? screen.field(name) : std::string(usual);
}

Html Planning::slot(std::string_view form) const {
    if (refused_ == form && !reason_.empty()) return html(R"(<p id="said-{}" class="planning-said" role="alert">{}</p>)", form, reason_);
    return html(R"(<p id="said-{}" hidden></p>)", form);
}

Html planningFields(const Planning& plan) {
    return html(R"(<input type="hidden" name="return" value="{}"><input type="hidden" name="teamId" value="{}">)",
        plan.address(), plan.team);
}

Html sprintFields(const Planning& plan) {
    auto fields = planningFields(plan);
    fields += html(R"(<input type="hidden" name="sprintId" value="{}">)", plan.sprint);
    return fields;
}

Html optionRow(std::string_view value, std::string_view label, std::string_view chosen) {
    return html(R"(<option value="{}" {}>{}</option>)", value, selected(value == chosen), label);
}

Json numberOf(const std::string& typed) {
    if (typed.empty()) return {};
    const auto number = portus::js_number(typed);
    return number ? Json(*number) : Json(typed);
}

std::string instantOf(const std::string& typed) {
    const auto at = portus::parse_iso8601_ms(typed + (typed.size() == 16 ? ":00+09:00" : "+09:00"));
    return at ? portus::iso_time(*at) : typed;
}

std::string textOr(const Json& value, std::string_view usual) {
    return value.is_null() ? std::string(usual) : value.is_string() ? value.as_string() : value.dump();
}

portus::Reply finishPlanning(Planning& plan, std::string form, std::string part, const Answer& answer, const std::string& next) {
    if (answer.error.empty()) return Screen::go(next.empty() ? plan.address() : next);
    plan.only({std::move(part)});
    plan.refuse(std::move(form), answer.error, answer.status);
    return showPlanning(plan);
}

portus::Reply showPlanning(Planning& plan) {
    const auto& teams = plan.teams();
    // An unknown team shows the choice of teams and nothing else.
    if (!plan.team.empty() && find(teams, "id", Json(plan.team)).is_null()) plan.team = plan.sprint = "";
    Html body;
    // Everything below stands on the backlog; without it there is only the reason.
    const auto readable = [&] {
        if (plan.wants({"planning-musa", "planning-view", "planning-table"})) plan.current();
        if (plan.wants({"planning-new-task", "task-ai-members", "planning-ai", "planning-pf"})) plan.members();
        if (plan.wants({"planning-new-task", "planning-table", "planning-phase", "planning-guidance"})) plan.projects();
        if (plan.wants({"planning-musa", "planning-view", "planning-sprint", "planning-reason", "planning-table", "planning-group-form", "planning-phase", "planning-guidance"})) plan.data();
        return plan.error.empty();
    };
    if (!plan.team.empty() && plan.error.empty() && readable()) {
        const bool edits = plan.canEdit();
        const auto part = [&](std::initializer_list<std::string_view> names, auto build) { if (plan.wants(names)) body += build(plan); };
        part({"planning-musa"}, musaPart);
        part({"planning-guidance"}, guidancePart);
        if (edits) {
            part({"planning-ai"}, aiMembersPart);
            part({"planning-new-sprint"}, newSprintPart);
            part({"planning-pf", "pf-projects", "pf-specs", "pf-spec", "pf-implementation", "pf-revisions"}, praeformaPart);
            part({"planning-new-task", "task-ai-members"}, newTaskPart);
        }
        part({"planning-view"}, viewPart);
        part({"planning-phase"}, phasePart);
        part({"planning-sprint"}, sprintParts);
        part({"planning-group-form"}, groupPart);
        part({"planning-reason"}, reasonPart);
        part({"planning-table"}, tablePart);
    }
    // A reading failure is known only now, so the line at the top is made last.
    auto top = plan.error.empty() ? plan.slot("planning") : html(R"(<p id="said-planning" class="planning-said" role="alert">{}</p>)", plan.error);
    return plan.screen.show({"バックログとスプリント", path, plan.address(), "planning.css",
        html(R"(<div class="planning-page"><h1>バックログとスプリント</h1>{}{}{}</div>)", teamPart(plan), top, body), plan.status});
}

void addPlanningScreens(Screens& screens) {
    screens.get(path, [](Screen& screen) {
        Planning plan(screen);
        return showPlanning(plan);
    });
    screens.post("/tasks/planning/tasks", addTask);
    screens.post("/tasks/planning/groups", groupTasks);
    screens.post("/tasks/planning/ungroup", [](Screen& screen) {
        Planning plan(screen);
        return finishPlanning(plan, "planning", "said-planning", screen.send("DELETE", plan.api("/groups/") + portus::percent_encode_component(screen.field("group")), Json::object()));
    });
    screens.post("/tasks/planning/order", moveUp);
    screens.post("/tasks/planning/assign", assign);
    addSprintForms(screens);
    addPhaseForms(screens);
    addMemberForms(screens);
    addPraeformaForms(screens);
}
}
