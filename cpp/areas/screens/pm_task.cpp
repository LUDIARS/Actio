// Domain: web-frontend
// One task over the list of /pm/{id}: its fields, the check of its text, and its commits and tests.
#include "pm.hpp"
#include "portus/util.hpp"

namespace actio::screens::pm {
namespace {
std::string taskApi(std::string_view id) { return "/api/pm/tasks/" + portus::percent_encode_component(id); }

Html bullets(const Json& values, bool code) {
    Html rows;
    for (const auto& value : values.items())
        rows += code ? html("<li><code>{}</code></li>", value.as_string()) : html("<li>{}</li>", value.as_string());
    return html("<ul>{}</ul>", rows);
}

Html evidence(const Screen& screen, const std::string& task) {
    static constexpr std::array<Word, 3> coverage{{{"found", "対応テストあり"}, {"missing", "対応テストが見つかりません"}, {"unknown", "判定できません"}}};
    const auto commits = screen.get(taskApi(task) + "/related-commits");
    const auto tests = commits.error.empty() ? screen.get(taskApi(task) + "/test-coverage") : commits;
    if (!tests.error.empty()) return html(R"(<p class="pm-error" role="alert">{}</p>)", tests.error);
    Html rows, trouble;
    if (const auto& error = commits.body.at("error").as_string(); !error.empty()) trouble = html(R"(<div class="pm-muted">{}</div>)", error);
    const auto& related = commits.body.at("relatedCommits").items();
    for (const auto& commit : related)
        rows += html(R"(<li><code>{}</code> {} <span class="pm-muted">({})</span></li>)", commit.at("hash").as_string().substr(0, 7),
            commit.at("message").as_string(), commit.at("author").as_string());
    return html(R"(<div class="pm-result">{}<strong>関連コミット ({})</strong><ul>{}</ul><strong>テスト: {}</strong>{}</div>)", trouble,
        related.size(), rows, wordFor(coverage, tests.body.at("testCoverage")), bullets(tests.body.at("testFiles"), true));
}

Html validation(const Json& result) {
    Html issues, suggestions;
    for (const auto& issue : result.at("issues").items())
        issues += html(R"(<li class="pm-issue-{}">{}</li>)", issue.at("severity").as_string(), issue.at("message").as_string());
    if (!issues.empty()) issues = html("<div><strong>問題点:</strong><ul>{}</ul></div>", issues);
    if (!result.at("suggestions").items().empty())
        suggestions = html("<div><strong>改善提案:</strong>{}</div>", bullets(result.at("suggestions"), false));
    return html(R"(<div class="pm-result"><div class="pm-strong">充実度スコア: {}/100</div>{}{}</div>)", result.at("score").dump(), issues, suggestions);
}

Html validationPart(const Html& result, const std::string& error) {
    return html(R"(<div id="pm-validation">{}{}</div>)", result,
        error.empty() ? Html() : html(R"(<p class="pm-error" role="alert">検証エラー: {}</p>)", error));
}
}

Html taskWindow(const Screen& screen, const std::string& project, const std::string& status, const std::string& address) {
    const auto id = screen.field("task");
    if (id.empty()) return {};
    const auto frame = [&](const std::string& title, const Html& body) {
        const Link back(address);
        return html(R"(<div class="pm-window"><a class="pm-window-back" href="{}" data-swap="pm-detail" data-keep-url tabindex="-1" aria-label="閉じる"></a>
<section class="card" role="dialog" aria-label="{}"><div class="pm-card-head"><h3>{}</h3><a class="button" role="button" href="{}" data-swap="pm-detail" data-keep-url aria-label="閉じる">×</a></div>{}</section></div>)",
            back, title, title, back, body);
    };
    const auto answer = screen.get(taskApi(id));
    const auto& task = answer.body;
    if (!answer.error.empty() || task.at("projectId").as_string() != project)
        return frame("タスク", html(R"(<p class="pm-error">エラー: {}</p>)", answer.error.empty() ? "Task not found" : answer.error));

    Html outside, description;
    if (const auto& link = task.at("externalUrl").as_string(); !link.empty())
        outside = html(R"(<a class="pm-outside" href="{}" target="_blank" rel="noopener noreferrer">外部リンク (#{})</a>)", Link(link), task.at("externalId").as_string());
    if (const auto& text = task.at("description").as_string(); !text.empty())
        // A line break right after <pre> is not part of its text.
        description = html("<div class=\"pm-description\"><strong>説明:</strong><pre>\n{}</pre></div>", text);
    Html checks;
    if (!screen.field("validated").empty()) {
        const auto read = screen.get(taskApi(id) + "/validation");
        checks = validationPart(read.error.empty() ? validation(read.body) : Html(), read.error);
    } else {
        checks = validationPart({}, {});
    }
    return frame(task.at("title").as_string(), html(R"({}
<div class="pm-fields"><div><strong>ステータス:</strong> {}</div><div><strong>優先度:</strong> {}</div><div><strong>担当者:</strong> {}</div><div><strong>納期:</strong> {}</div><div><strong>見積工数:</strong> {}</div><div><strong>マイルストーン:</strong> {}</div></div>
{}
<form class="pm-window-action" method="post" action="/pm/{}/tasks/{}/validate" data-swap="pm-validation"><input type="hidden" name="return"><button><span class="idle">タスク検証</span><span class="busy">検証中...</span></button></form>
<form class="pm-window-action" action="/pm/{}" data-swap="pm-evidence"><input type="hidden" name="status" value="{}"><input type="hidden" name="task" value="{}"><button name="evidence" value="1"><span class="idle">関連コミットとテスト</span><span class="busy">取得中...</span></button></form>
<div id="pm-evidence">{}</div>
{})", outside, wordFor(statuses, task.at("status")), priorityWord(task), shown(task.at("assignees")), shown(task.at("dueDate")),
        hours(task.at("estimatedHours")), shown(task.at("milestoneName")), description, project, id, project, status, id,
        screen.field("evidence").empty() ? Html() : evidence(screen, id), checks));
}

void addTask(Screens& screens) {
    screens.post("/pm/{id}/tasks/{task}/validate", [](Screen& screen) {
        const auto project = projectAddress(screen.call.param("id")), task = screen.call.param("task");
        const auto answer = screen.send("POST", taskApi(task) + "/validate", Json::object());
        const auto back = withQuery(screen.returnTo(project), "task", task);
        if (answer.error.empty()) return Screen::go(withQuery(back, "validated", "1"));
        return screen.show({"タスク検証", "/pm", project, "pm.css",
            html(R"(<div class="pm-page"><a class="button" role="button" href="{}">← タスク</a>{}</div>)", Link(back), validationPart({}, answer.error)), answer.status});
    });
}
}
