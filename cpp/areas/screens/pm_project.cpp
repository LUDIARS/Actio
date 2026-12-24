// Domain: web-frontend
// /pm/{id}: the state of the synchronization, its conflicts, the reminders and the task list.
#include <algorithm>
#include <map>
#include "pm.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens::pm {
namespace {
// Everything a change can alter. The window over the page stays.
constexpr std::string_view changing = "pm-filters pm-sync pm-conflicts pm-tasks";
constexpr std::string_view news = "pm.changed pm.sync_completed pm.task_updated";

struct View {
    std::string id, status, message;
    std::string error, conflictError, reminderError;
    int code = 200;

    std::string address() const { return withQuery(projectAddress(id), "status", status); }
    // The answer to a refused change, for a browser that swaps parts: what the reader sees and typed stays.
    bool refused(const Screen& screen) const {
        return code >= 400 && screen.call.request.method == "POST" && !screen.call.request.headers.get("x-actio-parts").empty();
    }
};

std::string knownStatus(const std::string& value) {
    return std::ranges::find(statuses, std::string_view(value), &Word::first) == statuses.end() ? std::string() : value;
}

Html message(const View& view) {
    if (!view.error.empty()) return html(R"(<div id="pm-message"><div class="message error sticky-message" role="alert">{}</div></div>)", view.error);
    if (!view.message.empty()) return html(R"(<div id="pm-message"><div class="message" role="status">{}</div></div>)", view.message);
    return html(R"(<div id="pm-message"></div>)");
}

Html heading(const Json& project) {
    const auto& id = project.at("id").as_string();
    return html(R"(<div class="pm-heading"><div class="pm-title"><a class="button" role="button" href="/pm">← 一覧</a><h1>{}</h1><span class="badge">{}</span></div>
<div class="pm-buttons"><form method="post" action="/pm/{}/sync" data-swap="pm-message {}"><input type="hidden" name="return"><button class="primary"><span class="idle">同期実行</span><span class="busy">同期中...</span></button></form><a class="button" role="button" href="/pm/{}/analytics">分析</a></div></div>)",
        project.at("name").as_string(), project.at("source").as_string(), id, changing, id);
}

Html filters(const View& view, const Json& tasks) {
    std::map<std::string_view, std::size_t> counts;
    for (const auto& task : tasks.items()) ++counts[task.at("status").as_string()];
    Html links;
    const auto add = [&](std::string_view value, std::string_view label, std::size_t count) {
        const Link to(withQuery(projectAddress(view.id), "status", value));
        links += view.status == value
            ? html(R"(<a class="button primary" aria-current="true" href="{}" data-swap="pm-message pm-filters pm-tasks">{} ({})</a>)", to, label, count)
            : html(R"(<a class="button" href="{}" data-swap="pm-message pm-filters pm-tasks">{} ({})</a>)", to, label, count);
    };
    add("", "全て", tasks.items().size());
    for (const auto& [value, label] : statuses) add(value, label, counts[value]);
    return html(R"(<div id="pm-filters" class="pm-filters" role="group" aria-label="状態" data-live="{}">{}</div>)", news, links);
}

Html syncPanel(const Json& status, const Json& project) {
    static constexpr std::array<Word, 3> states{{{"idle", "待機中"}, {"syncing", "同期中"}, {"error", "前回エラー"}}};
    Html facts;
    if (!status.is_null()) {
        const auto& last = status.at("lastResult");
        Html result, errors;
        if (!last.is_null()) {
            const auto count = [&](std::string_view name) { return last.at(name).dump(); };
            result = html(R"(<div class="pm-muted">前回: 新規 {} / 更新 {} / 完了 {} / 変化なし {} / コンフリクト {}</div>)",
                count("created"), count("updated"), count("closed"), count("unchanged"), count("conflicts"));
        }
        for (const auto& error : last.at("errors").items()) errors += html("<li>{}</li>", error.as_string());
        if (!errors.empty()) errors = html(R"(<ul class="pm-sync-errors">{}</ul>)", errors);
        facts = html(R"(<div class="card pm-panel"><div class="pm-facts"><span><strong>同期状態:</strong> {}</span><span><strong>最終成功:</strong> {}</span><span><strong>定期同期:</strong> {} 分ごと</span></div>{}{}</div>)",
            wordFor(states, status.at("status")), syncedAt(status.at("lastSyncedAt")), project.at("syncIntervalMinutes").dump(), result, errors);
    }
    return html(R"(<div id="pm-sync" data-live="{}">{}</div>)", news, facts);
}

Html reminderMessage(const std::string& text, bool wrong) {
    if (text.empty()) return html(R"(<div id="pm-reminder-message"></div>)");
    return wrong ? html(R"(<div id="pm-reminder-message"><p class="pm-error" role="alert">{}</p></div>)", text)
                 : html(R"(<div id="pm-reminder-message"><p class="pm-saved" role="status">{}</p></div>)", text);
}

Html reminderPreview(const Json& found) {
    return html(R"(<div id="pm-reminder-preview"><p class="pm-muted">納期間近 {} 件・納期超過 {} 件 (通知は送っていません)</p></div>)",
        found.at("warningCount").dump(), found.at("overdueCount").dump());
}

Html reminders(const View& view, const Answer& answer, bool saved) {
    if (!answer.error.empty())
        return html(R"(<div id="pm-reminders"><p class="pm-error">読み込みエラー: {}</p></div>)", answer.error);
    const auto& settings = answer.body;
    // The second button belongs to a form of its own, so that it never saves.
    return html(R"html(<div id="pm-reminders"><div class="card pm-panel"><h4>リマインダー</h4>
<form method="post" action="/pm/{}/reminders/check" id="pm-reminder-check" data-swap="pm-reminder-message pm-reminder-preview"><input type="hidden" name="return"></form>
<form class="pm-reminders" method="post" action="/pm/{}/reminders" data-draft data-swap="pm-reminders pm-reminder-message"><input type="hidden" name="return">
<label>納期の<input type="number" name="days" min="0" max="30" value="{}">日前から警告</label>
<label>通知時刻<input type="time" name="time" value="{}"></label>
<label><input type="checkbox" name="overdue" value="1" {}>納期超過を通知</label>
<label><input type="checkbox" name="daily" value="1" {}>日次レポート</label>
<button class="primary"><span class="idle">保存</span><span class="busy">保存中...</span></button><button form="pm-reminder-check">対象を確認</button></form>
{}<div id="pm-reminder-preview"></div></div></div>)html", view.id, view.id, settings.at("deadlineWarningDays").dump(), settings.at("dailyCheckTime").as_string(),
        checked(settings.at("overdueCheckEnabled").as_bool()), checked(settings.at("dailyCheckEnabled").as_bool()),
        view.reminderError.empty() ? reminderMessage(saved ? "保存しました" : "", false) : reminderMessage(view.reminderError, true));
}

Html conflictMessage(const std::string& error) {
    return error.empty() ? html(R"(<div id="pm-conflict-error"></div>)")
                         : html(R"(<div id="pm-conflict-error"><p class="pm-error" role="alert">{}</p></div>)", error);
}

Html conflict(const std::string& project, const Json& one) {
    const auto& ours = one.at("localVersion");
    const auto& theirs = one.at("externalVersion");
    Html rows;
    for (const std::string_view field : {"title", "description", "status", "priority", "assignees", "labels", "dueDate", "milestoneName"}) {
        const auto left = shown(ours.at(field)), right = shown(theirs.at(field));
        if (left != right) rows += html("<tr><td>{}</td><td>{}</td><td>{}</td></tr>", field, left, right);
    }
    const auto title = shown(theirs.at("title"));
    return html(R"(<div class="pm-conflict"><div class="pm-strong">{}</div>
<table><thead><tr><th>項目</th><th>Actio 側</th><th>外部</th></tr></thead><tbody>{}</tbody></table>
<form class="pm-buttons" method="post" action="/pm/{}/conflicts/{}" aria-label="{} の解決" data-swap="{} pm-conflict-error"><input type="hidden" name="return">
<button name="use" value="force_external">外部を採用</button><button name="use" value="keep_local">Actio 側を採用</button><button name="use" value="merge"><span class="idle">LLM でマージ</span><span class="busy">処理中...</span></button></form></div>)",
        title, rows, project, one.at("id").as_string(), title, changing);
}

Html conflictList(const View& view, const Json& conflicts) {
    Html panel;
    if (const auto count = conflicts.items().size()) {
        Html all;
        for (const auto& one : conflicts.items()) all += conflict(view.id, one);
        panel = html(R"(<div class="card pm-panel pm-conflicts"><strong>解決待ちのコンフリクト: {}件</strong> <span class="pm-muted">Actio と外部の両方で同じ項目が変更されました</span>{}{}</div>)",
            count, conflictMessage(view.conflictError), all);
    }
    return html(R"(<div id="pm-conflicts" data-live="{}">{}</div>)", news, panel);
}

Html taskRow(const View& view, const Json& task) {
    const auto& address = task.at("externalUrl").as_string();
    const auto& priority = task.at("priority").as_string();
    Html outside, labels;
    if (!address.empty())
        outside = html(R"( <a class="pm-outside" href="{}" target="_blank" rel="noopener noreferrer">#{}</a>)", Link(address), task.at("externalId").as_string());
    for (const auto& label : task.at("labels").items()) labels += html(R"(<span class="badge">{}</span>)", label.as_string());
    if (!labels.empty()) labels = html(R"(<div class="pm-labels">{}</div>)", labels);
    return html(R"(<tr><td><div><a class="pm-open" id="pm-task-{}" href="{}" data-swap="pm-detail" data-keep-url>{}</a>{}</div>{}</td><td><span class="badge">{}</span></td><td><span class="pm-priority-{}">{}</span></td><td>{}</td><td>{}</td><td>{}</td></tr>)",
        task.at("id").as_string(), Link(withQuery(view.address(), "task", task.at("id").as_string())), task.at("title").as_string(), outside, labels,
        wordFor(statuses, task.at("status")), priority, priorityWord(task), shown(task.at("assignees")), shown(task.at("dueDate")),
        shown(task.at("milestoneName")));
}

Html taskTable(const View& view, const Json& tasks) {
    Html rows;
    for (const auto& task : tasks.items())
        if (view.status.empty() || task.at("status").as_string() == view.status) rows += taskRow(view, task);
    if (rows.empty()) rows = html(R"(<tr class="pm-none"><td colspan="6">タスクがありません</td></tr>)");
    return html(R"(<div id="pm-tasks" class="card pm-table" data-live="{}"><table><thead><tr><th>タイトル</th><th>ステータス</th><th>優先度</th><th>担当者</th><th>納期</th><th>マイルストーン</th></tr></thead><tbody>{}</tbody></table></div>)",
        news, rows);
}

portus::Reply render(const Screen& screen, View view) {
    const auto show = [&](std::string title, const Html& body) {
        return screen.show({std::move(title), "/pm", view.address(), "pm.css", body, view.code});
    };
    if (view.refused(screen))
        return show("プロジェクト管理", html("<div>{}{}{}</div>", view.error.empty() ? Html() : message(view),
            view.conflictError.empty() ? Html() : conflictMessage(view.conflictError),
            view.reminderError.empty() ? Html() : reminderMessage(view.reminderError, true)));

    // The window alone needs nothing of the page below it.
    const bool below = screen.call.request.headers.get("x-actio-parts").empty() || screen.wants("pm-sync") || screen.wants("pm-tasks")
        || screen.wants("pm-conflicts") || screen.wants("pm-reminders");
    const auto api = projectApi(view.id);
    Answer project, tasks, conflicts, status, settings;
    if (below) {
        const auto read = [&](Answer& into, bool wanted, const std::string& address) {
            if (wanted) into = screen.get(address);
            return into.error.empty();
        };
        if (!read(project, true, api)) return failed(screen, view.address(), project);
        if (!read(tasks, screen.wants("pm-filters") || screen.wants("pm-tasks"), api + "/tasks")) return failed(screen, view.address(), tasks);
        if (!read(conflicts, screen.wants("pm-conflicts"), api + "/conflicts")) return failed(screen, view.address(), conflicts);
        // The rest of the page is still useful without these two.
        if (!read(status, screen.wants("pm-sync"), api + "/sync/status")) status.body = Json();
        read(settings, screen.wants("pm-reminders"), api + "/reminders");
    }
    const auto notice = screen.call.request.method == "GET" ? screen.field("notice") : std::string();
    if (notice == "synced") {
        const auto& last = status.body.at("lastResult");
        view.message = last.is_null() ? "同期完了" : "同期完了: 新規" + last.at("created").dump() + "件, 更新" + last.at("updated").dump()
            + "件, 完了" + last.at("closed").dump() + "件";
    }
    return show(project.body.at("name").as_string(), html(R"(<div class="pm-page">{}{}{}{}{}{}{}{}</div>)",
        heading(project.body), message(view), filters(view, tasks.body.at("tasks")), syncPanel(status.body, project.body),
        reminders(view, settings, notice == "saved"), conflictList(view, conflicts.body.at("conflicts")),
        taskTable(view, tasks.body.at("tasks")),
        html(R"(<div id="pm-detail">{}</div>)", screen.wants("pm-detail") || screen.wants("pm-evidence") || screen.wants("pm-validation")
            ? taskWindow(screen, view.id, view.status, view.address()) : Html())));
}

View viewOf(const Screen& screen, const std::string& back) {
    View view;
    view.id = screen.call.param("id");
    const auto query = back.find('?');
    if (query != std::string::npos) view.status = knownStatus(portus::parse_query_string(back.substr(query + 1)).at("status").as_string());
    return view;
}

// Ends a change: back to the page, or the page again with what was wrong at `place`.
portus::Reply finish(const Screen& screen, const Answer& answer, std::string_view notice, std::string View::*place, std::string_view before = {}) {
    auto view = viewOf(screen, screen.returnTo(projectAddress(screen.call.param("id"))));
    if (answer.error.empty()) return Screen::go(withQuery(view.address(), "notice", notice));
    view.*place = std::string(before) + answer.error;
    view.code = answer.status;
    return render(screen, std::move(view));
}
}

void addProject(Screens& screens) {
    screens.get("/pm/{id}", [](Screen& screen) {
        View view;
        view.id = screen.call.param("id");
        view.status = knownStatus(screen.field("status"));
        return render(screen, std::move(view));
    });
    screens.post("/pm/{id}/sync", [](Screen& screen) {
        return finish(screen, screen.send("POST", projectApi(screen.call.param("id")) + "/sync", Json::object()), "synced", &View::error, "同期エラー: ");
    });
    screens.post("/pm/{id}/conflicts/{conflict}", [](Screen& screen) {
        const auto conflict = "/api/pm/conflicts/" + portus::percent_encode_component(screen.call.param("conflict"));
        const auto use = screen.field("use");
        return finish(screen, use == "merge" ? screen.send("POST", conflict + "/auto-merge", Json::object())
            : screen.send("POST", conflict + "/resolve", Json::object({{"resolution", use}})), "", &View::conflictError);
    });
    screens.post("/pm/{id}/reminders", [](Screen& screen) {
        const auto typed = screen.field("days");
        const auto days = portus::js_number(typed);
        return finish(screen, screen.send("PUT", projectApi(screen.call.param("id")) + "/reminders", Json::object({
            {"deadlineWarningDays", days ? Json(*days) : Json(typed)}, {"dailyCheckEnabled", !screen.field("daily").empty()},
            {"dailyCheckTime", screen.field("time")}, {"overdueCheckEnabled", !screen.field("overdue").empty()}})),
            "saved", &View::reminderError, "保存エラー: ");
    });
    screens.post("/pm/{id}/reminders/check", [](Screen& screen) {
        const auto answer = screen.send("POST", projectApi(screen.call.param("id")) + "/reminders/test", Json::object());
        if (!answer.error.empty()) return finish(screen, answer, "", &View::reminderError, "確認エラー: ");
        const auto view = viewOf(screen, screen.returnTo(projectAddress(screen.call.param("id"))));
        // Only the counts change, so the settings being edited stay.
        return screen.show({"リマインダー", "/pm", view.address(), "pm.css",
            html(R"(<div class="pm-page"><a class="button" role="button" href="{}">← タスク</a>{}{}</div>)", Link(view.address()), reminderMessage("", false), reminderPreview(answer.body))});
    });
}
}
