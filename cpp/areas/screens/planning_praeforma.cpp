// Domain: web-frontend
// Work that comes from Praeforma (Pf): review a spec into the backlog, follow whether specs are built, and take over
// remarks from live reviews. Pf answers over the network, so every list waits until the reader asks for it.
//
// What is open here lives in the address of each request (pfProject, pfSpec, ...), not in the address of the page:
// loading the page again never waits for Pf.
#include "planning.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens {
using portus::Json;
namespace {
constexpr std::string_view planned = "planning-musa planning-guidance planning-view planning-sprint planning-table";
constexpr std::array<Choice, 6> buildStates{{{"unregistered", "タスク未登録"}, {"in_progress", "実装タスク未完了"}, {"returned", "差し戻し・追加作業あり"},
    {"specification_changed", "仕様変更・再確認が必要"}, {"awaiting_confirmation", "タスク完了・人間確認待ち"}, {"completed", "人間確認済み・完了"}}};
constexpr std::array<Choice, 4> remarkStates{{{"open", "未対応"}, {"in_progress", "対応中"}, {"resolved", "対応済み"}, {"rejected", "却下"}}};
constexpr std::array<Choice, 3> specNotices{{{"spec-created", "バックログへ登録しました。割付後にスプリントへの影響を確認できます。"},
    {"spec-updated", "精査結果を既存タスクへ反映しました。スプリントへの影響を確認してください。"},
    {"spec-known", "この仕様は登録済みです。再取得して既存タスクを精査してください。"}}};
constexpr std::array<Choice, 2> buildNotices{{{"build-confirmed", "人間の確認を記録しました。"},
    {"build-changed", "対象タスクを更新しました。完了後に人間確認へ進みます。"}}};
constexpr std::array<Choice, 6> remarkNotices{{{"remark-created", "バックログへ登録しました。"}, {"remark-known", "この仕様修正タスクは登録済みです。"},
    {"remark-created-applied", "バックログへ登録しました。 Pf を対応中にしました。"}, {"remark-known-applied", "この仕様修正タスクは登録済みです。 Pf を対応中にしました。"},
    {"remark-created-failed", "バックログへ登録しました。 Pf への反映に失敗しました。Pf の画面で対応中にしてください"},
    {"remark-known-failed", "この仕様修正タスクは登録済みです。 Pf への反映に失敗しました。Pf の画面で対応中にしてください"}}};

std::string encoded(const std::string& value) { return portus::percent_encode_component(value); }

std::string projectApi(const Planning& plan, std::string_view rest) {
    return plan.api("/praeforma/projects/" + encoded(plan.screen.field("pfProject")) + std::string(rest));
}

// The page's own address with what is open here.
std::string here(const Planning& plan, std::initializer_list<std::string_view> names) {
    auto address = plan.address();
    for (const auto name : names) address = withQuery(address, name, plan.screen.field(name));
    return address;
}

Html keep(const Planning& plan, std::initializer_list<std::string_view> names) {
    auto fields = planningFields(plan);
    for (const auto name : names) fields += html(R"(<input type="hidden" name="{}" value="{}">)", name, plan.screen.field(name));
    return fields;
}

Html alertOf(const Answer& answer) { return answer.error.empty() ? Html() : html(R"(<p role="alert">{}</p>)", answer.error); }
Html said(std::string_view text) { return text.empty() ? Html() : html(R"(<p role="status">{}</p>)", text); }

std::string joined(const Json& lines) {
    std::string all;
    for (const auto& line : lines.items()) all += (all.empty() ? "" : " / ") + line.as_string();
    return all.empty() ? "なし" : all;
}

// Who, by when and how long: the same three questions for everything that enters the backlog.
Html workFields(Planning& plan, std::string_view form, std::string_view group, std::string_view dueLabel, std::string_view css, bool must) {
    const auto need = Flag("required")(must);
    return html(R"(<label class="{}">担当者<select name="assigneeId" {}>{}</select></label>
<label class="{}">{}<input name="deadline" type="datetime-local" {} value="{}"></label>
<label class="{}">見積工数（分）<input name="estimatedMinutes" type="number" min="1" {} value="{}"></label>)",
        css, need, assigneeOptions(plan, group, plan.typed(form, "assigneeId")), css, dueLabel, need, plan.typed(form, "deadline"),
        css, need, plan.typed(form, "estimatedMinutes"));
}

Html projectsPart(Planning& plan) {
    Html choices, trouble;
    const auto chosen = plan.screen.field("pfProject");
    if (!plan.screen.field("pf").empty()) {
        const auto answer = plan.screen.get(plan.api("/praeforma/projects"));
        trouble = alertOf(answer);
        for (const auto& project : answer.body.at("items").items())
            choices += optionRow(project.at("id").as_string(), project.at("name").as_string(), chosen);
    }
    return html(R"(<div id="pf-projects"><a class="button" role="button" href="{}" data-swap="pf-projects" data-keep-url>Pf プロジェクトを取得</a>{}
<form action="/tasks/planning" data-swap="pf-specs pf-spec pf-implementation pf-revisions">{}<input type="hidden" name="pf" value="1">
<label>プロジェクト<select id="pf-project" name="pfProject" data-auto>{}{}</select></label><noscript><button>表示</button></noscript></form></div>)",
        Link(withQuery(here(plan, {"pfProject"}), "pf", "1")), trouble, planningFields(plan), optionRow("", "選択", chosen), choices);
}

Html specsPart(Planning& plan) {
    if (plan.screen.field("pfProject").empty()) return html(R"(<div id="pf-specs"></div>)");
    const auto answer = plan.screen.get(projectApi(plan, "/specs"));
    const auto chosen = plan.screen.field("pfSpec");
    auto choices = optionRow("", "選択", chosen);
    for (const auto& spec : answer.body.at("items").items())
        choices += optionRow(spec.at("id").as_string(), spec.at("code").as_string() + ' ' + spec.at("title").as_string() + " (" + spec.at("status").as_string() + ")", chosen);
    return html(R"(<div id="pf-specs">{}<form action="/tasks/planning" data-swap="pf-spec">{}<input type="hidden" name="pf" value="1">
<label>仕様<select id="pf-spec-choice" name="pfSpec" data-auto>{}</select></label><noscript><button>表示</button></noscript></form></div>)",
        alertOf(answer), keep(plan, {"pfProject"}), choices);
}

Html specPart(Planning& plan) {
    const auto id = plan.screen.field("pfSpec");
    if (plan.screen.field("pfProject").empty() || id.empty()) return html(R"(<div id="pf-spec">{}</div>)", plan.slot("spec"));
    const auto answer = plan.screen.get(projectApi(plan, "/specs/" + encoded(id)));
    if (!answer.error.empty()) return html(R"(<div id="pf-spec">{}{}</div>)", alertOf(answer), plan.slot("spec"));
    const auto& spec = answer.body.at("spec");
    const auto& existing = answer.body.at("existingTask");
    Html acceptance, registered;
    for (const auto& one : answer.body.at("acceptance").items()) if (one.at("enabled").as_bool()) acceptance += html("<li>{}</li>", one.at("text").as_string());
    if (!existing.is_null()) registered = html(R"(<details open><summary>登録済みタスクの要件（今回の精査結果で更新）</summary><pre>{}</pre><p>現在の見積: {} 分</p></details>)",
        existing.at("requirements").as_string(), textOr(existing.at("estimatedMinutes"), "未設定"));
    return html(R"html(<div id="pf-spec">{}<form class="planning-form" method="post" action="/tasks/planning/praeforma/spec" data-draft data-swap="pf-spec {}">{}
<input type="hidden" name="fingerprint" value="{}"><input type="hidden" name="existingFingerprint" value="{}">
<h3>{}: {}</h3><p>仕様版 {} / {}</p><pre>{}</pre><ul>{}</ul><p>前提条件: {}</p><p>事後条件: {}</p>{}
<label>精査結果・残る作業<textarea name="reviewNote" required placeholder="実装との差分、今回取り組む内容、確認事項">
{}</textarea></label>{}{}
<button {}>{}</button></form></div>)html", said(labelOf(specNotices, plan.screen.field("notice"))), planned, keep(plan, {"pfProject", "pfSpec"}),
        answer.body.at("fingerprint").as_string(), existing.at("fingerprint").as_string(), spec.at("code").as_string(), spec.at("title").as_string(),
        textOr(spec.at("version"), ""), spec.at("status").as_string(), spec.at("description").as_string(), acceptance, joined(spec.at("preconditions")),
        joined(spec.at("postconditions")), registered, plan.typed("spec", "reviewNote"),
        workFields(plan, "spec", "spec-ai-members", "タスク締め切り", "", true), plan.slot("spec"),
        disabled(spec.at("status") == Json("obsolete")), existing.is_null() ? "精査して登録" : "再精査して更新");
}

Html buildForm(Planning& plan, const Json& item, const std::string& key, bool confirms) {
    const auto typed = [&](std::string_view name) { return plan.typed("implementation", name); };
    const bool ready = confirms && item.at("state") == Json("awaiting_confirmation");
    const auto action = plan.typed("implementation", "work", "backlog");
    Html rows, confirmation;
    for (const auto& task : item.at("tasks").items())
        rows += html("<li>{} — {}（{}）</li>", task.at("title").as_string(), task.at("status").as_string(), task.at("id").as_string());
    if (const auto& given = item.at("confirmation"); !given.is_null())
        confirmation = html("<p>人間確認: {} / {}<br>{}</p>", given.at("confirmedAt").as_string(), given.at("actorId").as_string(), given.at("note").as_string());
    auto tasks = optionRow("", "選択", typed("taskId"));
    const auto answer = plan.screen.get("/api/tasks?kind=task&team_id=" + encoded(plan.team));
    for (const auto& task : answer.body.at("tasks").items())
        tasks += optionRow(task.at("id").as_string(), task.at("title").as_string() + " (" + task.at("status").as_string() + ")", typed("taskId"));
    return html(R"html(<form class="planning-form pf-build" method="post" action="/tasks/planning/praeforma/implementation" data-draft data-swap="pf-implementation {}">{}
<input type="hidden" name="pfItem" value="{}"><input type="hidden" name="fingerprint" value="{}">
<h3>{}</h3><p>{}</p><ul>{}</ul>{}
<label>操作<select name="work">{}{}<option value="confirm" {} {}>人間が確認して完了にする</option></select></label>
<label class="for-link">既存タスク<select name="taskId">{}</select></label>
<label class="for-backlog">追加作業<input name="title" maxlength="200" value="{}"></label>{}
<label><span class="not-confirm">作業内容・現行仕様との差分</span><span class="for-confirm">人間が確認した内容</span><textarea name="note" required maxlength="5000">
{}</textarea></label>{}{}
<button class="for-backlog">バックログを追加</button><button class="for-link">現行仕様に関連付け</button><button class="for-confirm" {}>確認済みとして完了</button></form>)html",
        planned, keep(plan, {"pfProject"}), key, item.at("fingerprint").as_string(), item.at("title").as_string(),
        labelOf(buildStates, item.at("state").as_string()), rows, confirmation, optionRow("backlog", "追加作業をバックログへ登録", action),
        optionRow("link", "既存タスクを現行仕様に関連付ける", action), selected(action == "confirm" && ready), disabled(!ready), tasks, typed("title"),
        workFields(plan, "implementation", "implementation-ai-members", "締め切り", "for-backlog", false), typed("note"),
        confirms ? Html() : html("<p>完了の確認には、Actio にチームリーダーとしてログインしてください。</p>"), plan.slot("implementation"), disabled(!ready));
}

Html implementationPart(Planning& plan) {
    if (plan.screen.field("pfProject").empty()) return html(R"(<div id="pf-implementation"></div>)");
    const auto chosen = plan.screen.field("pfItem");
    const bool asked = !plan.screen.field("pfBuild").empty() || !chosen.empty();
    Answer answer;
    if (asked) answer = plan.screen.get(projectApi(plan, "/implementation"));
    auto choices = optionRow("", "選択", chosen);
    Html form;
    for (const auto& item : answer.body.at("items").items()) {
        const auto key = item.at("kind").as_string() + '/' + item.at("id").as_string();
        choices += optionRow(key, (item.at("kind") == Json("scenario") ? "シナリオ: " : "仕様: ") + item.at("title").as_string() + " — "
            + std::string(labelOf(buildStates, item.at("state").as_string())), chosen);
        if (key == chosen) form = buildForm(plan, item, key, answer.body.at("canConfirm").as_bool());
    }
    return html(R"(<div id="pf-implementation"><details id="pf-builds" {}><summary>仕様・シナリオの実装状況と人間確認</summary>
<p>タスク完了 → 人間確認 → 完了。追加バックログで差し戻し、仕様変更で再確認になります。</p>
<a class="button" role="button" href="{}" data-swap="pf-implementation" data-keep-url>実装状況を更新</a>{}
<form action="/tasks/planning" data-swap="pf-implementation">{}<input type="hidden" name="pfBuild" value="1">
<label>確認対象<select id="pf-item" name="pfItem" data-auto>{}</select></label><noscript><button>表示</button></noscript></form>{}{}</details></div>)",
        open(asked), Link(withQuery(here(plan, {"pfProject", "pfItem"}), "pfBuild", "1")), alertOf(answer), keep(plan, {"pfProject"}), choices, form,
        said(labelOf(buildNotices, plan.screen.field("notice"))));
}

// "3. text" to "text": the list numbers its rows itself.
std::string_view withoutNumber(std::string_view line) {
    const auto digits = line.find_first_not_of("0123456789");
    return digits != 0 && digits != std::string_view::npos && line.substr(digits).starts_with(". ") ? line.substr(digits + 2) : line;
}

Html remarkForm(Planning& plan, const Json& detail) {
    const auto& task = detail.at("task");
    const auto& existing = detail.at("existingTask");
    const auto& status = task.at("status").as_string();
    Html lines, images;
    for (const auto& remark : detail.at("annotations").items()) lines += html("<li>{}</li>", withoutNumber(remark.at("line").as_string()));
    for (const auto& image : detail.at("images").items()) {
        const auto& shot = image.at("shotId").as_string();
        images += html(R"(<figure><img src="{}" alt="ショット {}" loading="lazy"><figcaption>ショット {}</figcaption></figure>)", Link(image.at("path").as_string()), shot, shot);
    }
    const auto rest = !existing.is_null()
        ? html("<p>Actio のタスク {} ({}) として登録済みです。</p>", existing.at("id").as_string(), existing.at("status").as_string())
        : html(R"(<label>精査結果・取り組む内容<textarea name="note" required placeholder="指摘の解釈、今回取り組む内容、確認事項">
{}</textarea></label>{}<button {}>バックログへ登録</button>)", plan.typed("revision", "note"),
            workFields(plan, "revision", "revision-ai-members", "タスク締め切り", "", true), disabled(status == "resolved" || status == "rejected"));
    return html(R"html(<form class="planning-form" method="post" action="/tasks/planning/praeforma/revision" data-draft data-swap="pf-revisions {}">{}
<h3>{}</h3><p>シーン: {} / {} / revision {}</p><ol>{}</ol>{}{}</form>)html", planned, keep(plan, {"pfProject", "pfStatus", "pfRemark"}),
        task.at("title").as_string(), detail.at("scene").as_string(), labelOf(remarkStates, status), textOr(task.at("revision"), ""), lines, images, rest);
}

Html revisionsPart(Planning& plan) {
    if (plan.screen.field("pfProject").empty()) return html(R"(<div id="pf-revisions"></div>)");
    const auto status = plan.screen.field("pfStatus"), chosen = plan.screen.field("pfRemark");
    const bool asked = !labelOf(remarkStates, status).empty();
    Answer list, detail;
    if (asked) list = plan.screen.get(projectApi(plan, "/revision-tasks?status=" + status + "&offset=0"));
    if (asked && !chosen.empty()) detail = plan.screen.get(projectApi(plan, "/revision-tasks/" + encoded(chosen)));
    const bool read = asked && list.error.empty();
    const auto to = [&](std::string_view state, std::string_view remark) {
        return Link(withQuery(withQuery(here(plan, {"pfProject"}), "pfStatus", state), "pfRemark", remark));
    };
    Html tabs, rows;
    for (const auto& [id, label] : remarkStates)
        tabs += html(R"(<a class="button" role="button" href="{}" data-swap="pf-revisions" data-keep-url>{}{}</a> )", to(id, ""),
            label, read ? " (" + textOr(list.body.at("counts").at(id), "0") + ")" : std::string());
    for (const auto& item : list.body.at("items").items()) {
        const auto& registered = list.body.at("registered").items();
        const bool known = std::ranges::any_of(registered, [&](const Json& one) { return one.at("pfTaskId") == item.at("id"); });
        rows += html(R"(<li><a class="button" role="button" href="{}" data-swap="pf-revisions" data-keep-url>{}</a> {} / {}{}</li>)", to(status, item.at("id").as_string()),
            item.at("title").as_string(), labelOf(remarkStates, item.at("status").as_string()), item.at("app").at("name").as_string(), known ? " / Actio 登録済み" : "");
    }
    return html(R"(<div id="pf-revisions"><details id="pf-remarks" {}><summary>仕様修正 (ライブレビューの指摘)</summary><div role="group" aria-label="状態">{}</div>{}{}{}{}{}{}{}</details></div>)",
        open(asked), tabs, alertOf(list), !read ? Html() : rows.empty() ? html("<p>該当する仕様修正タスクはありません。</p>") : html("<ul>{}</ul>", rows),
        list.body.at("hasMore").as_bool() ? html("<p>表示は新しい 50 件までです。</p>") : Html(), alertOf(detail),
        detail.body.is_null() || !detail.error.empty() ? Html() : remarkForm(plan, detail.body), plan.slot("revision"),
        said(labelOf(remarkNotices, plan.screen.field("notice"))));
}

portus::Reply saveSpec(Screen& screen) {
    Planning plan(screen);
    const auto known = screen.field("existingFingerprint");
    const auto answer = screen.send("POST", projectApi(plan, "/specs/" + encoded(screen.field("pfSpec")) + "/backlog"), Json::object({
        {"fingerprint", screen.field("fingerprint")}, {"assigneeId", screen.field("assigneeId")}, {"existingFingerprint", known.empty() ? Json() : Json(known)},
        {"deadline", instantOf(screen.field("deadline"))}, {"estimatedMinutes", numberOf(screen.field("estimatedMinutes"))}, {"reviewNote", screen.field("reviewNote")}}));
    return finishPlanning(plan, "spec", "pf-spec", answer, withQuery(withQuery(here(plan, {"pfProject", "pfSpec"}), "pf", "1"), "notice",
        answer.body.at("created").as_bool() ? "spec-created" : known.empty() ? "spec-known" : "spec-updated"));
}

portus::Reply changeBuild(Screen& screen) {
    Planning plan(screen);
    const auto action = screen.field("work"), item = screen.field("pfItem");
    const auto cut = std::min(item.find('/'), item.size());
    auto input = Json::object({{"action", action}, {"note", screen.field("note")}, {"fingerprint", screen.field("fingerprint")}});
    if (action == "link") input.set("taskId", screen.field("taskId"));
    if (action == "backlog") {
        input.set("title", screen.field("title"));
        input.set("assigneeId", screen.field("assigneeId"));
        input.set("deadline", instantOf(screen.field("deadline")));
        input.set("estimatedMinutes", numberOf(screen.field("estimatedMinutes")));
    }
    const auto answer = screen.send("POST", projectApi(plan, "/implementation/" + encoded(item.substr(0, cut)) + '/' + encoded(item.substr(std::min(cut + 1, item.size())))), input);
    return finishPlanning(plan, "implementation", "pf-implementation", answer,
        withQuery(here(plan, {"pfProject", "pfItem"}), "notice", action == "confirm" ? "build-confirmed" : "build-changed"));
}

portus::Reply saveRemark(Screen& screen) {
    Planning plan(screen);
    const auto answer = screen.send("POST", projectApi(plan, "/revision-tasks/" + encoded(screen.field("pfRemark")) + "/backlog"), Json::object({
        {"assigneeId", screen.field("assigneeId")}, {"deadline", instantOf(screen.field("deadline"))},
        {"estimatedMinutes", numberOf(screen.field("estimatedMinutes"))}, {"note", screen.field("note")}}));
    const auto& written = answer.body.at("writeback").at("state");
    return finishPlanning(plan, "revision", "pf-revisions", answer, withQuery(here(plan, {"pfProject", "pfStatus", "pfRemark"}), "notice",
        std::string(answer.body.at("created").as_bool() ? "remark-created" : "remark-known")
            + (written == Json("applied") ? "-applied" : written == Json("failed") ? "-failed" : "")));
}
}

Html praeformaPart(Planning& plan) {
    Html parts;
    const auto part = [&](std::initializer_list<std::string_view> names, Html (*build)(Planning&)) {
        if (plan.wants({"planning-pf"}) || plan.wants(names)) parts += build(plan);
    };
    part({"pf-projects"}, projectsPart);
    part({"pf-specs"}, specsPart);
    part({"pf-spec"}, specPart);
    part({"pf-implementation"}, implementationPart);
    part({"pf-revisions"}, revisionsPart);
    const bool used = !plan.screen.field("pf").empty() || !plan.screen.field("pfProject").empty();
    return html(R"(<div id="planning-pf"><details id="pf" {}><summary>Pf の仕様を精査してバックログへ登録</summary>{}</details></div>)", open(used), parts);
}

void addPraeformaForms(Screens& screens) {
    screens.post("/tasks/planning/praeforma/spec", saveSpec);
    screens.post("/tasks/planning/praeforma/implementation", changeBuild);
    screens.post("/tasks/planning/praeforma/revision", saveRemark);
}
}
