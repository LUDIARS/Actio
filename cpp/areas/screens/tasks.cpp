// /tasks: the list with its filters, and the form that creates and edits a task.
#include <algorithm>
#include <array>
#include "portus/text.hpp"
#include "portus/util.hpp"
#include "screen.hpp"
#include "task_pull_requests.hpp"

namespace actio::screens {
namespace {
using portus::Json;
using Choice = std::pair<std::string_view, std::string_view>;

constexpr std::array<Choice, 5> statuses{{{"open", "未着手"}, {"in_progress", "進行中"}, {"blocked", "ブロック"},
                                          {"done", "完了"}, {"cancelled", "キャンセル"}}};
constexpr std::array<Choice, 4> priorities{{{"low", "低"}, {"medium", "中"}, {"high", "高"}, {"critical", "最優先"}}};
constexpr std::array<Choice, 3> kinds{{{"task", "タスク"}, {"goal", "目標"}, {"issue", "イシュー"}}};
constexpr std::array<Choice, 2> executors{{{"human", "人間"}, {"ai", "AI"}}};
constexpr std::array<Choice, 3> scopes{{{"owned", "自分が作成"}, {"assigned", "自分が担当"}, {"all", "全て"}}};

// What a finished change leaves in the address, so that no link can put its own words on the page.
constexpr std::array<Choice, 3> notices{{{"created", "タスクを作成しました"}, {"updated", "タスクを更新しました"},
                                         {"deleted", "削除しました"}}};

template<std::size_t Size>
std::string_view labelOf(const std::array<Choice, Size>& choices, std::string_view value) {
    const auto found = std::ranges::find(choices, value, &Choice::first);
    return found == choices.end() ? std::string_view() : found->second;
}

template<std::size_t Size>
Html options(const std::array<Choice, Size>& choices, std::string_view chosen) {
    Html all;
    for (const auto& [value, label] : choices) all += html(R"(<option value="{}" {}>{}</option>)", value, selected(value == chosen), label);
    return all;
}

struct Filters {
    std::string kind = "task", scope = "owned", status, q, category, assignee;

    // Unknown words fall back, because the address is the reader's to edit.
    static Filters read(const Json& query) {
        const auto text = [&](std::string_view name) { return std::string(portus::trim(query.at(name).as_string())); };
        Filters filters{text("kind"), text("scope"), text("status"), text("q"), query.at("category").as_string(), text("assignee")};
        if (filters.kind != "all" && labelOf(kinds, filters.kind).empty()) filters.kind = "task";
        if (labelOf(scopes, filters.scope).empty()) filters.scope = "owned";
        if (labelOf(statuses, filters.status).empty()) filters.status.clear();
        return filters;
    }

    std::string address() const {
        std::string at = "/tasks";
        const Filters plain;
        const auto add = [&](std::string_view name, const std::string& value, const std::string& usual) {
            if (value != usual) at = withQuery(at, name, value);
        };
        add("kind", kind, plain.kind);
        add("scope", scope, plain.scope);
        add("status", status, plain.status);
        add("q", q, plain.q);
        add("category", category, plain.category);
        add("assignee", assignee, plain.assignee);
        return at;
    }

    Filters with(std::string Filters::*field, std::string_view value) const {
        Filters changed = *this;
        changed.*field = value;
        return changed;
    }
};

Html message(const std::string& text, bool failed) {
    if (text.empty()) return html(R"(<div id="tasks-message"></div>)");
    return failed ? html(R"(<div id="tasks-message"><div class="message error" role="alert">Error: {}</div></div>)", text)
                  : html(R"(<div id="tasks-message"><div class="message" role="status">{}</div></div>)", text);
}

Html heading(bool formOpen) {
    return html(R"(<div id="tasks-head" class="page-header tasks-heading"><h1>タスク</h1><a class="button primary" role="button" href="{}" data-swap="tasks-head tasks-form" data-keep-url>{}</a></div>)",
        Link(formOpen ? "/tasks" : "/tasks?new=1"), formOpen ? "閉じる" : "+ 新規作成");
}

// The form's own values: an existing task from the API, or what the reader typed before a refusal.
struct Form {
    std::string id;
    Json task = Json::object();
};

Html labelled(std::string_view name, const Html& control) { return html(R"(<label><span>{}</span>{}</label>)", name, control); }

Html dueButtons() {
    // Built in Japan time, as people read "today" here.
    constexpr std::int64_t day = 24 * 60 * 60 * 1000;
    const auto now = portus::now_ms();
    const std::chrono::sys_time<std::chrono::milliseconds> japan{std::chrono::milliseconds(now + 9 * 60 * 60 * 1000)};
    const int weekday = static_cast<int>(std::chrono::weekday(std::chrono::floor<std::chrono::days>(japan)).c_encoding());
    Html buttons;
    for (const auto& [ahead, label] : std::array<std::pair<int, std::string_view>, 3>{{{0, "今日"}, {1, "明日"}, {(6 - weekday + 7) % 7, "今週末"}}})
        buttons += html(R"(<button type="button" data-fill="task-deadline" value="{}T23:59">{}</button>)",
            japanInput(now + ahead * day).substr(0, 10), label);
    return buttons;
}

Html form(const Form& form, const Json& categories) {
    const auto text = [&](std::string_view name) -> const std::string& { return form.task.at(name).as_string(); };
    const auto either = [&](std::string_view name, std::string_view usual) { return text(name).empty() ? std::string(usual) : text(name); };
    const auto& minutes = form.task.at("estimatedMinutes");
    Html known;
    for (const auto& category : categories.items()) known += html(R"(<option value="{}"></option>)", category.as_string());
    const auto fields = html(R"html(<div class="fields">{}{}{}{}{}
<label class="only-ai"><span>AI 実行者 (任意)</span><input type="text" name="aiExecutor" placeholder="codex/impl-from-design" value="{}"></label>
<label class="due"><span>期限</span><input type="datetime-local" id="task-deadline" name="deadline" value="{}"><div>{}</div></label>
<label class="minutes"><span>見積(分)</span><input type="number" name="estimatedMinutes" min="0" value="{}"></label></div>)html",
        labelled("種別", html(R"(<select name="kind">{}</select>)", options(kinds, either("kind", "task")))),
        labelled("カテゴリ (カンマ区切り)", html(R"(<input type="text" name="category" list="task-category-list" placeholder="開発, 学習" value="{}"><datalist id="task-category-list">{}</datalist>)",
            text("category"), known)),
        labelled("ステータス", html(R"(<select name="status">{}</select>)", options(statuses, either("status", "open")))),
        labelled("優先度", html(R"(<select name="priority">{}</select>)", options(priorities, either("priority", "medium")))),
        labelled("作業者", html(R"(<select name="executorType">{}</select>)", options(executors, either("executorType", "human")))),
        text("aiExecutor"), japanInput(text("deadline")), dueButtons(), minutes.is_number() ? minutes.dump() : std::string());
    const Link action(form.id.empty() ? "/tasks" : "/tasks/" + portus::percent_encode_component(form.id));
    // A line break right after <textarea> is not part of its text.
    return html(R"html(<div id="tasks-form"><form class="task-form" method="post" action="{}" data-draft data-swap="tasks-head tasks-message tasks-form tasks-filters tasks-list">
<h3>{}</h3>
<input type="hidden" name="return">
<input type="text" name="title" aria-label="タイトル" placeholder="タイトル *" value="{}">
<textarea name="description" aria-label="説明" placeholder="説明 (任意)" rows="2">
{}</textarea>
<textarea name="requirements" aria-label="要件" placeholder="要件 (任意)" rows="2">
{}</textarea>
<div class="only-issue"><textarea name="publicSummary" aria-label="公開用の要約" placeholder="公開用の要約 (任意。パブリックイシューには本文・要件の代わりにこれだけを出します)" maxlength="1000" rows="2">
{}</textarea>
<label><input type="checkbox" name="publicHidden" value="1" {}> パブリックイシューに出さない</label></div>
{}
<div class="task-form-buttons"><button class="primary">{}</button><a class="button" role="button" href="/tasks" data-swap="tasks-head tasks-form" data-keep-url>キャンセル</a></div>
</form></div>)html", action, form.id.empty() ? "新規タスク" : "タスクを編集", text("title"), text("description"), text("requirements"),
        text("publicSummary"), checked(form.task.at("publicHidden").as_bool()), fields, form.id.empty() ? "作成" : "更新");
}

Html filterRow(std::string_view name, std::string_view label, std::string_view css, const Filters& filters,
               std::string Filters::*field, const std::vector<Choice>& choices) {
    Html links;
    for (const auto& [value, text] : choices) {
        const auto to = filters.with(field, value);
        links += filters.*field == value
            ? html(R"(<a aria-current="true" href="{}" data-swap="tasks-message tasks-filters tasks-list">{}</a>)", Link(to.address()), text)
            : html(R"(<a href="{}" data-swap="tasks-message tasks-filters tasks-list">{}</a>)", Link(to.address()), text);
    }
    return html(R"(<div class="tasks-filter-row{}" role="group" aria-label="{}"><span class="tasks-filter-label">{}</span>{}</div>)", css, name, label, links);
}

Html filterRows(const Filters& filters, const Json& categories) {
    std::vector<Choice> kindChoices(kinds.begin(), kinds.end()), statusChoices{{"", "全ステータス"}};
    kindChoices.emplace_back("all", "全て");
    statusChoices.insert(statusChoices.end(), statuses.begin(), statuses.end());
    Html known;
    bool listed = filters.category.empty();
    for (const auto& category : categories.items()) {
        listed = listed || category.as_string() == filters.category;
        known += html(R"(<option {}>{}</option>)", selected(category.as_string() == filters.category), category.as_string());
    }
    if (!listed) known += html(R"(<option selected>{}</option>)", filters.category);
    Html clear;
    if (!filters.q.empty() || !filters.category.empty() || !filters.assignee.empty()) {
        Filters rest = filters;
        rest.q = rest.category = rest.assignee = "";
        clear = html(R"(<a href="{}" data-swap="tasks-message tasks-filters tasks-list">条件をクリア</a>)", Link(rest.address()));
    }
    return html(R"html(<div id="tasks-filters">{}{}{}
<form class="tasks-filter-row tasks-search" role="search" aria-label="タスク検索" action="/tasks" data-swap="tasks-message tasks-filters tasks-list">
<span class="tasks-filter-label">検索</span>
<input type="hidden" name="kind" value="{}"><input type="hidden" name="scope" value="{}"><input type="hidden" name="status" value="{}">
<input type="search" id="tasks-q" name="q" aria-label="タイトルで検索" placeholder="タイトルで検索" value="{}">
<select id="tasks-category" name="category" aria-label="カテゴリ" data-auto><option value="">全カテゴリ</option>{}</select>
<input type="text" id="tasks-assignee" name="assignee" aria-label="担当 (ユーザ ID)" placeholder="担当 (ユーザ ID)" value="{}">
<button>検索</button>{}</form></div>)html",
        filterRow("種別", "種別", " kinds", filters, &Filters::kind, kindChoices),
        filterRow("対象", "対象", "", filters, &Filters::scope, {scopes.begin(), scopes.end()}),
        filterRow("ステータス", "状態", "", filters, &Filters::status, statusChoices),
        filters.kind, filters.scope, filters.status, filters.q, known, filters.assignee, clear);
}

std::string_view toneOfStatus(std::string_view status) {
    return status == "in_progress" ? "accent" : status == "blocked" ? "red" : status == "done" ? "green" : "muted";
}

std::string_view toneOfPriority(std::string_view priority) {
    return priority == "medium" ? "accent" : priority == "high" ? "orange" : priority == "critical" ? "red" : "muted";
}

Html tags(const Json& task) {
    const auto& status = task.at("status").as_string();
    const auto& priority = task.at("priority").as_string();
    const auto& assignee = task.at("assigneeId").as_string();
    auto made = html(R"(<span class="tag filled tone-{}">{}</span><span class="tag tone-{}">{}</span>)",
        toneOfStatus(status), labelOf(statuses, status), toneOfPriority(priority), labelOf(priorities, priority));
    if (task.at("kind") == Json("goal")) made += html(R"(<span class="tag task-goal">目標</span>)");
    if (task.at("kind") == Json("issue"))
        made += html(R"(<span class="tag tone-orange">{}</span>)", task.at("publicHidden").as_bool() ? "イシュー (非公開)" : "イシュー");
    if (task.at("creatorType") == Json("ai")) made += html(R"(<span class="tag light task-sub">AI</span>)");
    if (assignee.starts_with("ai:") && assignee.size() > 3)
        made += html(R"(<span class="tag light tone-accent" title="責任者は AI メンバーです">責任者: AI ({})</span>)", assignee.substr(3));
    if (task.at("executorType") == Json("ai")) {
        const auto& executor = task.at("aiExecutor").as_string();
        made += html(R"(<span class="tag light tone-accent">作業: AI{}</span>)", executor.empty() ? "" : " (" + executor + ")");
    }
    if (task.at("isCriticalPath").as_bool()) made += html(R"(<span class="tag filled tone-red">クリティカルパス</span>)");
    if (task.at("criticalPathError") == Json("cycle")) made += html(R"(<span class="tag light tone-red">依存が循環</span>)");
    return made;
}

Html card(const Json& task, const Json& page) {
    const auto& id = task.at("id").as_string();
    const auto& title = task.at("title").as_string();
    Html more = pullRequests(task.at("pluginPayload"));
    if (const auto& blockers = task.at("blockedBy").items(); !blockers.empty()) {
        std::string names;
        for (const auto& blocker : blockers) {
            const auto found = std::ranges::find_if(page.items(), [&](const Json& other) { return other.at("id") == blocker; });
            names += (names.empty() ? "" : "、") + (found == page.items().end() ? "一覧外のタスク" : found->at("title").as_string());
        }
        more += html(R"(<div class="task-sub">先行タスク: {}</div>)", names);
    }
    Html categories;
    for (const auto& part : portus::split(task.at("category").as_string(), ',')) {
        const auto name = portus::trim(part);
        if (!name.empty()) categories += html(R"(<span class="{}">{}</span>)", name == "要整理" ? "untidy" : "", name);
    }
    if (!categories.empty()) more += html(R"(<div class="task-categories">{}</div>)", categories);
    return html(R"(<div class="task-card" id="task-{}"><div class="task-line">{}<span class="task-title">{}</span><span class="task-due">期限: {}</span></div>{}
<details class="task-detail" id="detail-{}" data-src="/tasks/{}/detail"><summary class="task-detail-toggle">詳細</summary><div class="task-detail-body" data-body><p class="task-detail-note">読み込み中...</p></div></details>
<div class="task-actions">
<form method="post" action="/tasks/{}/status" data-swap="tasks-message tasks-list"><input type="hidden" name="return"><select id="status-{}" name="status" aria-label="{}のステータス" data-auto>{}</select></form>
<a class="button" role="button" href="/tasks?edit={}" data-swap="tasks-head tasks-message tasks-form" data-keep-url>編集</a>
<form method="post" action="/tasks/{}/delete" data-confirm="このタスクを削除しますか？" data-swap="tasks-message tasks-list"><input type="hidden" name="return"><button>削除</button></form>
</div></div>)", id, tags(task), title, japanTime(task.at("deadline").as_string()), more, id, id, id, id, title,
        options(statuses, task.at("status").as_string()), id, id);
}

Html list(const Filters& filters, const Json& page) {
    const auto& tasks = page.at("tasks");
    Html cards, more;
    for (const auto& task : tasks.items()) cards += card(task, tasks);
    if (const auto& cursor = page.at("nextCursor").as_string(); !cursor.empty())
        more = html(R"(<div class="tasks-load-more"><a class="button" role="button" href="{}" data-append="tasks-cards" data-swap="tasks-more" data-keep-url>さらに読み込む</a></div>)",
            Link(withQuery(filters.address(), "cursor", cursor)));
    if (tasks.items().empty()) cards = html(R"(<p class="note">タスクはありません</p>)");
    return html(R"(<div id="tasks-list" data-live="tasks.changed"><div id="tasks-cards" class="{}">{}</div><div id="tasks-more">{}</div></div>)",
        tasks.items().empty() ? "" : "tasks-list", cards, more);
}

struct View {
    Filters filters;
    std::string cursor, notice, error;
    std::optional<Form> form;
    int status = 200;
};

portus::Reply render(const Screen& screen, View view) {
    // A refused change touches the message and the form only, so the rows the reader has loaded stay.
    const bool partial = view.status >= 400 && screen.call.request.method == "POST" && !screen.call.request.headers.get("x-actio-parts").empty();
    Json categories, page = Json::object({{"tasks", Json::array()}});
    if (screen.wants("tasks-filters") || (view.form && screen.wants("tasks-form"))) categories = screen.get("/api/tasks/categories").body.at("items");
    if (!partial && (screen.wants("tasks-list") || screen.wants("tasks-more"))) {
        auto at = view.filters.address();
        at.replace(0, 6, "/api/tasks");
        at = withQuery(withQuery(withQuery(at, "sort", "personal"), "kind", view.filters.kind), "scope", view.filters.scope);
        auto answer = screen.get(withQuery(at, "cursor", view.cursor));
        if (answer.error.empty()) page = std::move(answer.body);
        else if (view.error.empty()) { view.error = answer.error; view.status = answer.status; }
    }
    const auto body = html(R"(<div class="tasks-page">{}{}{}{}{}</div>)", heading(view.form.has_value()),
        message(view.error.empty() ? view.notice : view.error, !view.error.empty()),
        view.form ? form(*view.form, categories) : html(R"(<div id="tasks-form"></div>)"),
        partial ? Html() : filterRows(view.filters, categories), partial ? Html() : list(view.filters, page));
    return screen.show({"タスク", "/tasks", view.filters.address(), "tasks.css", body, view.status});
}

portus::Reply index(Screen& screen) {
    View view{Filters::read(screen.call.request.query), screen.field("cursor"), std::string(labelOf(notices, screen.field("notice"))), {}, {}};
    if (const auto id = screen.field("edit"); !id.empty()) {
        // The list holds summaries. Read the whole task first, so that saving never empties what was not shown.
        auto answer = screen.get("/api/tasks/" + portus::percent_encode_component(id));
        if (answer.error.empty()) view.form = Form{id, answer.body.at("task")};
        else { view.error = answer.error; view.status = answer.status; }
    } else if (!screen.field("new").empty()) {
        view.form.emplace();
    }
    return render(screen, std::move(view));
}

portus::Reply detail(Screen& screen) {
    const auto answer = screen.get("/api/tasks/" + portus::percent_encode_component(screen.call.param("id")));
    const auto& task = answer.body.at("task");
    const auto& description = task.at("description").as_string();
    const auto& requirements = task.at("requirements").as_string();
    auto body = !answer.error.empty() ? html(R"(<p class="task-detail-error">Error: {}</p>)", answer.error)
        : description.empty() ? html(R"(<p class="task-detail-note">説明はありません</p>)")
                              : html(R"(<div class="task-detail-text">{}</div>)", description);
    if (!requirements.empty()) body += html(R"(<div class="task-detail-requirements"><strong>要件: </strong>{}</div>)", requirements);
    return portus::html(body.str(), answer.status, {{"Cache-Control", "no-store"}});
}

Json fromForm(const Screen& screen) {
    const auto text = [&](std::string_view name) {
        const auto typed = screen.field(name);
        const auto value = portus::ecma_trim(typed);
        return value.empty() ? Json() : Json(value);
    };
    const auto deadline = screen.field("deadline"), minutes = screen.field("estimatedMinutes");
    const auto number = portus::js_number(minutes);
    const bool byAi = screen.field("executorType") == "ai";
    return Json::object({{"title", text("title").as_string()}, {"description", text("description")}, {"requirements", text("requirements")},
        {"status", screen.field("status")}, {"kind", screen.field("kind")}, {"publicHidden", !screen.field("publicHidden").empty()},
        {"publicSummary", text("publicSummary")}, {"category", text("category")}, {"priority", screen.field("priority")},
        // The field has no zone; people type Japan time.
        {"deadline", deadline.empty() ? Json() : Json(deadline + "+09:00")},
        {"estimatedMinutes", minutes.empty() ? Json() : number ? Json(*number) : Json(minutes)},
        {"executorType", byAi ? "ai" : "human"}, {"aiExecutor", byAi ? text("aiExecutor") : Json()}});
}

portus::Reply save(Screen& screen) {
    const auto id = screen.call.request.params.find("id") ? screen.call.param("id") : std::string();
    const auto back = screen.returnTo("/tasks");
    auto input = fromForm(screen);
    Answer answer;
    if (input.at("title").as_string().empty()) answer = {{}, "タイトルは必須です", 400};
    else answer = id.empty() ? screen.send("POST", "/api/tasks", input)
                             : screen.send("PATCH", "/api/tasks/" + portus::percent_encode_component(id), input);
    if (answer.error.empty()) return Screen::go(withQuery(back, "notice", id.empty() ? "created" : "updated"));
    // Hand everything back as it was typed.
    const auto query = back.find('?');
    return render(screen, {Filters::read(query == std::string::npos ? Json::object() : portus::parse_query_string(back.substr(query + 1))),
                           {}, {}, answer.error, Form{id, std::move(input)}, answer.status});
}

portus::Reply change(Screen& screen, const Answer& answer, std::string_view notice) {
    const auto back = screen.returnTo("/tasks");
    if (answer.error.empty()) return Screen::go(withQuery(back, "notice", notice));
    const auto query = back.find('?');
    return render(screen, {Filters::read(query == std::string::npos ? Json::object() : portus::parse_query_string(back.substr(query + 1))),
                           {}, {}, answer.error, {}, answer.status});
}
}

void addTaskScreens(Screens& screens) {
    screens.get("/tasks", index);
    screens.get("/tasks/{id}/detail", detail);
    screens.post("/tasks", save);
    screens.post("/tasks/{id}", save);
    screens.post("/tasks/{id}/status", [](Screen& screen) {
        return change(screen, screen.send("PATCH", "/api/tasks/" + portus::percent_encode_component(screen.call.param("id")),
            Json::object({{"status", screen.field("status")}})), "");
    });
    screens.post("/tasks/{id}/delete", [](Screen& screen) {
        return change(screen, screen.send("DELETE", "/api/tasks/" + portus::percent_encode_component(screen.call.param("id")), Json::object()), "deleted");
    });
}
}
