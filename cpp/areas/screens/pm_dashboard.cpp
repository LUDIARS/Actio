// Domain: web-frontend
// /pm: the projects, and the form that connects a new one.
#include <optional>
#include "pm.hpp"
#include "portus/text.hpp"

namespace actio::screens::pm {
namespace {
// Nothing typed yet, or what the reader typed before a refusal.
struct Form {
    std::string name, source = "github", owner, repo, databaseId, minutes = "15", error;
};

Html heading(bool formOpen) {
    // The open form is not fetched again, because that would empty it.
    return html(R"(<div id="pm-head" class="pm-heading"><h1>プロジェクト管理</h1>{}</div>)", formOpen
        ? html(R"(<a class="button" role="button" href="#pm-create">+ プロジェクト作成</a>)")
        : html(R"(<a class="button" role="button" href="/pm?new=1" data-swap="pm-head pm-create" data-keep-url>+ プロジェクト作成</a>)"));
}

Html createError(const std::string& error) {
    return error.empty() ? html(R"(<div id="pm-create-error"></div>)")
                         : html(R"(<div id="pm-create-error"><p class="pm-error" role="alert">{}</p></div>)", error);
}

Html createForm(const Form& form) {
    // Each source keeps its own token field, so a choice changed by mistake loses nothing. A token never comes back.
    return html(R"html(<div id="pm-create"><form class="card pm-create" method="post" action="/pm" data-draft data-swap="pm-head pm-create pm-projects pm-create-error">
<h3>新規プロジェクト</h3>
<label>プロジェクト名<input type="text" name="name" value="{}" maxlength="200" required></label>
<label>データソース<select name="source"><option value="github" {}>GitHub Issues</option><option value="notion" {}>Notion Database</option></select></label>
<div class="only-github">
<label>Owner (ユーザー/組織)<input type="text" name="owner" value="{}" placeholder="例: octocat"></label>
<label>Repository<input type="text" name="repo" value="{}" placeholder="例: my-project"></label>
<label>APIトークン<input type="password" name="githubToken" autocomplete="off" placeholder="GitHub Personal Access Token"></label>
</div>
<div class="only-notion">
<label>Database ID<input type="text" name="databaseId" value="{}" placeholder="Notion Database ID"></label>
<label>APIトークン<input type="password" name="notionToken" autocomplete="off" placeholder="Notion Integration Token"></label>
</div>
<label>同期間隔 (分)<input type="number" name="minutes" value="{}" min="1" max="1440"></label>
{}
<div class="pm-buttons"><button class="primary"><span class="idle">作成</span><span class="busy">作成中...</span></button><a class="button" role="button" href="/pm" data-swap="pm-head pm-create" data-keep-url>キャンセル</a></div>
</form></div>)html", form.name, selected(form.source == "github"), selected(form.source == "notion"), form.owner, form.repo,
        form.databaseId, form.minutes, createError(form.error));
}

Html card(const Json& project) {
    static constexpr std::array<Word, 2> sources{{{"github", "GitHub Issues"}, {"notion", "Notion Database"}}};
    const auto& id = project.at("id").as_string();
    const auto& name = project.at("name").as_string();
    return html(R"(<div class="card pm-card"><div class="pm-card-head"><div><h3><a class="pm-open" href="/pm/{}">{}</a></h3><span class="badge">{}</span></div>
<form method="post" action="/pm/{}/delete" data-confirm="「{}」を削除しますか？" data-swap="pm-message pm-projects"><button>削除</button></form></div>
<div class="pm-card-facts"><div>同期間隔: {}分</div><div>最終同期: {}</div></div></div>)", id, name,
        wordFor(sources, project.at("source")), id, name, project.at("syncIntervalMinutes").dump(), syncedAt(project.at("lastSyncedAt")));
}

portus::Reply render(const Screen& screen, const std::optional<Form>& form, const std::string& error = {}, int status = 200) {
    Html message = error.empty() ? html(R"(<div id="pm-message"></div>)")
        : html(R"(<div id="pm-message"><div class="message error sticky-message" role="alert">エラー: {}</div></div>)", error);
    // After a refusal the page keeps everything but the message, so a typed token stays in the browser.
    if (status >= 400 && screen.call.request.method == "POST" && !screen.call.request.headers.get("x-actio-parts").empty())
        return screen.show({"プロジェクト管理", "/pm", "/pm", "pm.css", form ? createError(form->error) : message, status});
    Html projects;
    if (screen.wants("pm-projects")) {
        const auto answer = screen.get("/api/pm/projects");
        if (!answer.error.empty()) return failed(screen, "/pm", answer);
        for (const auto& project : answer.body.at("projects").items()) projects += card(project);
        projects = projects.empty()
            ? html(R"(<div class="card pm-empty">プロジェクトがありません。外部ソースと接続して始めましょう。</div>)")
            : html(R"(<div class="pm-cards">{}</div>)", projects);
    }
    return screen.show({"プロジェクト管理", "/pm", "/pm", "pm.css",
        html(R"(<div class="pm-page">{}{}{}<div id="pm-projects" data-live="pm.changed">{}</div></div>)", heading(form.has_value()), message,
            form ? createForm(*form) : html(R"(<div id="pm-create"></div>)"), projects), status});
}

portus::Reply create(Screen& screen) {
    Form form{screen.field("name"), screen.field("source") == "notion" ? "notion" : "github", screen.field("owner"),
              screen.field("repo"), screen.field("databaseId"), screen.field("minutes"), {}};
    const bool github = form.source == "github";
    const auto token = screen.field(github ? "githubToken" : "notionToken");
    const auto refuse = [&](std::string error, int status) {
        form.error = std::move(error);
        return render(screen, form, {}, status);
    };
    if (form.name.empty()) return refuse("プロジェクト名を入力してください", 400);
    if (github && form.owner.empty()) return refuse("Owner を入力してください", 400);
    if (github && form.repo.empty()) return refuse("Repository を入力してください", 400);
    if (!github && form.databaseId.empty()) return refuse("Database ID を入力してください", 400);
    if (token.empty()) return refuse("APIトークンを入力してください", 400);
    const auto minutes = portus::js_number(form.minutes);
    const auto answer = screen.send("POST", "/api/pm/projects", Json::object({{"name", form.name}, {"source", form.source},
        {"sourceConfig", github ? Json::object({{"owner", form.owner}, {"repo", form.repo}, {"token", token}})
                                : Json::object({{"databaseId", form.databaseId}, {"token", token}})},
        {"syncIntervalMinutes", minutes ? Json(*minutes) : Json(form.minutes)}}));
    return answer.error.empty() ? Screen::go("/pm") : refuse(answer.error, answer.status);
}
}

void addDashboard(Screens& screens) {
    screens.get("/pm", [](Screen& screen) { return render(screen, screen.field("new").empty() ? std::nullopt : std::optional(Form{})); });
    screens.post("/pm", create);
    screens.post("/pm/{id}/delete", [](Screen& screen) {
        const auto answer = screen.send("DELETE", projectApi(screen.call.param("id")), Json::object());
        return answer.error.empty() ? Screen::go("/pm") : render(screen, {}, answer.error, answer.status);
    });
}
}
