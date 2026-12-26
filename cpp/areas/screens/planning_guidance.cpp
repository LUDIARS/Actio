// Domain: web-frontend
// The support plan of a team inside /tasks/planning, and the hand-over of its tasks to Concordia. The whole form goes to
// the server for every change of its shape and comes back put together again.
#include <algorithm>
#include <array>
#include "planning.hpp"
#include "planning_guidance_form.hpp"
#include "planning_guidance_report.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens {
namespace {
using portus::Json;
std::string inProject(std::string path, const std::string& project) { return withQuery(std::move(path), "projectId", project); }

// Whether the browser swaps parts. Then a part that is left out stays as it is on the page.
bool partial(const Screen& screen) { return !screen.call.request.headers.get("x-actio-parts").empty(); }

Html alert(std::string_view text) { return text.empty() ? Html() : html(R"(<p role="alert">{}</p>)", text); }
Html status(std::string_view text) { return text.empty() ? Html() : html(R"(<p role="status">{}</p>)", text); }

// ---- The hand-over ----

struct Batch {
    // Empty parts are cleared; `keep` leaves them as they are.
    bool keepPreview = false, keepProgress = false, unresolved = false;
    Json preview, templates, progress;
    std::string error;
};

bool underWay(const Json& progress) {
    const auto& state = progress.at("execution").at("state").as_string();
    return state == "submitting" || state == "running" || state == "unknown";
}

struct Plan {
    Planning& page;
    std::string project;
    GuidanceForm form;
    Json report, cards;
    double revision = 0;
    // The plan's marks when it was last assessed and saved.
    std::string assessed, saved, fingerprint;
    std::string error, notice;
    int status = 200;
    // Parts of the answer that the reader's page may keep.
    // Set once the reader worked on it: a page that comes back after a while must not throw the changes away.
    bool touched = false;
    // Without a script nothing remembers which lists were open.
    bool unfold = false;
    bool keepForm = false, keepReport = false, keepCards = false, keepBatch = false;
    Batch batch;

    std::string mark() const { return guidanceMark(form.input); }
    bool isAssessed() const { return !assessed.empty() && assessed == mark(); }
    // Only a saved and assessed plan of a whole project can be handed over.
    bool ready() const { return page.sprint.empty() && !project.empty() && isAssessed() && saved == assessed; }
    Json tasks() const {
        if (project.empty()) return page.data().at("tasks");
        auto own = Json::array();
        for (const auto& task : page.data().at("tasks").items()) if (task.at("projectId").as_string() == project) own.push_back(task);
        return own;
    }
};

Html hiddenFields(Plan& plan) {
    auto fields = sprintFields(plan.page);
    fields += html(R"(<input type="hidden" name="project" value="{}"><input type="hidden" name="revision" value="{}">)", plan.project, Json(plan.revision).dump());
    return fields;
}

Html gate(Plan& plan) {
    const bool ready = plan.ready();
    return html(R"(<div id="guidance-gate" class="{}">{}<div class="terpsichore-actions">{}<button name="do" value="status">実行状態と残件を確認</button></div></div>)",
        ready ? "" : "closed", !ready && plan.page.canEdit() ? html("<p>全体バックログを選び、最新の支援計画を評価・保存すると委託できます。</p>") : Html(),
        plan.page.canEdit() ? html(R"(<button name="do" value="preview" class="guidance-assessed" {}>委託候補を確認</button>)", disabled(!ready)) : Html());
}

Html previewPart(Plan& plan) {
    const auto& batch = plan.batch;
    if (batch.preview.is_null() || !plan.page.canEdit()) return html(R"(<div id="guidance-batch"></div>)");
    const auto& tasks = batch.preview.at("tasks").items();
    Html names, workers;
    for (const auto& task : tasks) names += html("<li>{}</li>", task.at("title").as_string());
    for (const auto& one : batch.templates.at("templates").items())
        workers += html(R"(<option value="{}">{} ({})</option>)", one.at("callName").as_string(), one.at("title").as_string(), one.at("callName").as_string());
    // Over the service link the owner picks the worker while approving, so the page only says so.
    const bool onApproval = batch.templates.at("chosenOnApproval") == Json(true);
    const auto worker = onApproval
        ? html(R"(<input type="hidden" name="callName" value="concordia"><p>始まるのは、Concordia のカードで承認した後です。どの AI に任せるかも、そこで選びます。</p>)")
        : html(R"(<label>実装を委託するワーカー<select name="callName" required><option value="">選択してください</option>{}</select></label>{})",
            workers, workers.empty() ? html("<p>利用可能な実装委託テンプレートがありません。</p>") : Html());
    const auto stated = batch.preview.at("planRevision").as_number();
    return html(R"(<div id="guidance-batch"><p>委託候補 {} 件。対象は開始時に固定します。</p><ol>{}</ol>
<form method="post" action="/tasks/planning/guidance/execution" data-swap="guidance-batch guidance-progress">{}<input type="hidden" name="planRevision" value="{}"><input type="hidden" name="sourceFingerprint" value="{}">
{}
<button name="do" value="start" class="guidance-start" {}>この {} 件の実装をCcへ委託</button></form></div>)", tasks.size(), names, hiddenFields(plan),
        batch.preview.at("planRevision").dump(), batch.preview.at("sourceFingerprint").as_string(), worker,
        disabled(tasks.empty() || stated != plan.revision || underWay(batch.progress)), tasks.size());
}

Html progressPart(Plan& plan) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 6> words{{{"submitting", "受付確認中"}, {"running", "Ccで作業中"},
        {"unknown", "受付・継続結果を確認中"}, {"completed", "Ccの実行終了"}, {"partial", "残件あり"}, {"failed", "Ccの実行失敗"}}};
    const auto& batch = plan.batch;
    Html all;
    if (batch.unresolved) all += status("受付結果を確認してください。結果が分かるまで再送はしません。");
    if (const auto& execution = batch.progress.at("execution"); !execution.is_null()) {
        const auto& remote = batch.progress.at("remoteStatus").as_string();
        const auto& remaining = batch.progress.at("remainingTaskIds").items();
        const auto word = std::ranges::find(words, std::string_view(execution.at("state").as_string()), [](const auto& entry) { return entry.first; });
        Html ids, run, reason;
        if (const auto& text = batch.progress.at("remoteReason").as_string(); !text.empty()) reason = html("<p>Concordia からの説明: {}</p>", text);
        for (const auto& id : remaining) ids += html("<li>{}</li>", id.as_string());
        if (!ids.empty()) ids = html(R"(<details id="guidance-remaining"><summary>残件のタスクID</summary><ul>{}</ul></details>)", ids);
        if (const auto& id = execution.at("runId").as_string(); !id.empty()) run = html("<p>実行ID: <code>{}</code></p>", id);
        all += html(R"(<div role="status"><p>{}{}</p>{}<p>Actioで未完了: {} / {} 件</p>{}<p>Ccの実行終了後も、受入条件・レビュー・Actioの完了記録を確認します。</p>{}</div>)",
            remote == "blocked" ? "Ccで返事を待って止まっています" : remote == "awaiting-approval" ? "Concordia で承認を待っています" : word == words.end() ? std::string_view() : word->second, remote.empty() ? "" : " (" + remote + ")", reason, remaining.size(),
            execution.at("taskIds").items().size(), ids, run);
    } else if (!batch.progress.is_null()) {
        all += html("<p>このプロジェクトからの委託はまだありません。</p>");
    }
    return html(R"(<div id="guidance-progress">{}{}</div>)", all, alert(batch.error));
}

Html execution(Plan& plan) {
    if (plan.keepBatch) return html(R"(<form method="post" action="/tasks/planning/guidance/execution">{}</form>)", gate(plan));
    const auto body = plan.project.empty() ? html("<p>対象プロジェクトを選択してください。</p>")
        : html(R"(<form method="post" action="/tasks/planning/guidance/execution" data-swap="guidance-batch guidance-progress">{}{}</form>{}{})",
            hiddenFields(plan), gate(plan), plan.batch.keepPreview ? Html() : previewPart(plan), plan.batch.keepProgress ? Html() : progressPart(plan));
    return html(R"(<section id="guidance-execution" class="terpsichore-execution"><h3>MUSA の動作状況 · テルプシコラのバックログ実装委託</h3>
<p>未着手のAIタスクから、目的・受入条件・担当・見積りと依存関係が揃ったものを、一つの委託で順に進めます。人間のタスクや確認待ちは委託対象から外し、バックログに残します。</p>{}</section>)", body);
}

// ---- The plan ----

Html planForm(Plan& plan) {
    auto& page = plan.page;
    std::string_view range = "稼働中・計画中の全スプリント";
    if (!page.sprint.empty()) {
        range = page.sprintRow().at("name").as_string();
    }
    const bool assessed = plan.isAssessed();
    const auto leader = page.canEdit() ? html(R"(<button name="do" value="save" class="guidance-assessed" {}>支援計画を保存</button><button name="do" value="advice" class="guidance-assessed" {}>Geniusの判断を参照</button>)",
        disabled(!assessed), disabled(!assessed)) : Html();
    // Enter in a field presses the first button, which only reads the form again.
    return html(R"(<form id="guidance-form" method="post" action="/tasks/planning/guidance" data-draft="{}" data-swap="guidance-message guidance-form guidance-report guidance-cards guidance-when guidance-execution guidance-gate">
<button name="do" value="read" hidden></button>{}<input type="hidden" name="assessed" value="{}"><input type="hidden" name="saved" value="{}"><input type="hidden" name="fingerprint" value="{}">
<p>計画の範囲: {}。スプリント容量はチーム全体で評価します。</p>
{}
<div class="terpsichore-actions"><button name="do" value="assess">最新状況で評価</button>{}</div>
<p role="status" class="{}">定義を変更しました。再評価すると結果を更新できます。</p></form>)", plan.touched && plan.saved != plan.mark() ? "typed" : "", hiddenFields(plan), plan.assessed, plan.saved, plan.fingerprint, range,
        guidanceFields(plan.form, plan.tasks(), page.canEdit(), plan.unfold), leader, assessed ? "guidance-changed" : "");
}

Html panel(Plan& plan) {
    Html projects = html(R"(<option value="">チーム全体</option>)"), body;
    for (const auto& project : plan.page.projects().items())
        projects += html(R"(<option value="{}" {}>{}</option>)", project.at("code").as_string(), selected(project.at("code").as_string() == plan.project), project.at("name").as_string());
    if (!plan.form.input.is_null()) {
        const bool shown = plan.isAssessed() && !plan.report.is_null();
        if (!plan.keepForm) body += planForm(plan);
        if (!plan.keepReport) body += html(R"(<div id="guidance-report" class="terpsichore-report" aria-live="polite">{}</div>)", shown ? guidanceReport(plan.report) : Html());
        if (!plan.keepCards) body += html(R"(<div id="guidance-cards" class="terpsichore-report">{}</div>)", shown || plan.keepReport ? guidanceCards(plan.cards) : Html());
        if (!plan.keepReport) body += html(R"(<div id="guidance-when">{}</div>)", shown ? html("<small>評価日時: {}。容量は一定の処理量を仮定した目安です。</small>",
            japanTime(plan.report.at("generatedAt").as_string())) : Html());
        body += execution(plan);
    }
    return html(R"(<section id="planning-guidance" class="card terpsichore-panel"><h2>テルプシコラ — スクラム支援</h2>
<form action="/tasks/planning" data-swap="planning-guidance"><input type="hidden" name="teamId" value="{}"><input type="hidden" name="sprintId" value="{}"><input type="hidden" name="view" value="{}">
<label>UX計画の対象プロジェクト<select id="guidance-project" name="uxProject" data-auto>{}</select></label><noscript><button>表示</button></noscript></form>
<div id="guidance-message">{}{}</div>{}</section>)", plan.page.team, plan.page.sprint, plan.page.all ? "all" : "", projects, alert(plan.error), status(plan.notice), body);
}

void readProgress(Plan& plan) {
    if (plan.project.empty()) return;
    auto answer = plan.page.screen.get(inProject(plan.page.api("/terpsichore/execution"), plan.project));
    if (answer.error.empty()) plan.batch.progress = std::move(answer.body);
    else plan.batch.error = answer.error;
}

Plan readPlan(Planning& page, std::string project) {
    Plan plan{page};
    plan.project = std::move(project);
    auto answer = page.screen.get(withQuery(inProject(page.api("/terpsichore/plan"), plan.project), "sprintId", page.sprint));
    if (!answer.error.empty()) {
        plan.error = answer.error;
        plan.status = answer.status;
        return plan;
    }
    plan.form.input = answer.body.at("input");
    plan.report = answer.body.at("report");
    plan.revision = answer.body.at("plan").at("revision").as_number();
    plan.fingerprint = plan.report.at("sourceFingerprint").as_string();
    if (!plan.report.is_null()) plan.assessed = plan.mark();
    if (!answer.body.at("plan").is_null()) plan.saved = plan.mark();
    plan.error = answer.body.at("warning").as_string();
    readProgress(plan);
    return plan;
}

// ---- The answer to a form ----

portus::Reply show(Plan& plan) {
    // A script takes the parts it named. Without one, the panel stands alone with a way back.
    const auto body = html(R"(<div class="planning-page"><p><a href="{}">バックログとスプリントへ戻る</a></p>{}</div>)", Link(plan.page.address()), panel(plan));
    return plan.page.screen.show({"スクラム支援", "/tasks/planning", plan.page.address(), "planning.css", body, plan.status});
}

double numberIn(const Screen& screen, std::string_view name) { return portus::js_number(screen.field(name)).value_or(0); }

portus::Reply change(Screen& screen) {
    const auto action = screen.field("do");
    Planning page(screen);
    Plan plan{page};
    plan.project = screen.field("project");
    // A reader's form is switched off and sends nothing, so an assessment starts from the saved plan.
    if (!page.canEdit()) {
        auto stored = readPlan(page, plan.project);
        return show(stored);
    }
    plan.form = readGuidanceForm(screen.call.request.body, plan.tasks());
    plan.revision = numberIn(screen, "revision");
    plan.assessed = screen.field("assessed");
    plan.saved = screen.field("saved");
    plan.fingerprint = screen.field("fingerprint");
    const bool swaps = partial(screen);
    const bool reshaped = reshape(plan.form, action);
    plan.touched = true;
    const auto api = [&](const std::string& method, std::string_view rest, const Json& body) {
        auto answer = screen.send(method, page.api("/terpsichore/" + std::string(rest)), body);
        if (!answer.error.empty()) {
            plan.error = answer.error;
            plan.status = answer.status;
        }
        return answer;
    };
    const auto input = tidyGuidance(plan.form.input);
    const auto assess = [&] {
        const auto answer = api("POST", "assess", input);
        if (!answer.error.empty()) return;
        plan.report = answer.body.at("report");
        plan.fingerprint = plan.report.at("sourceFingerprint").as_string();
        plan.assessed = plan.mark();
    };
    // A page that swaps its parts still shows the assessment, unless the plan changed since.
    const auto keep = [&] { plan.keepReport = plan.keepCards = swaps && plan.isAssessed(); };
    plan.keepBatch = swaps;
    plan.unfold = !swaps;
    if (action == "assess") {
        assess();
        if (!plan.error.empty()) keep();
    } else if (action == "save" && plan.isAssessed()) {
        const auto answer = api("PUT", "plan", Json::object({{"input", input}, {"revision", plan.revision}, {"sourceFingerprint", plan.fingerprint}}));
        if (answer.error.empty()) {
            plan.revision = answer.body.at("plan").at("revision").as_number();
            plan.report = answer.body.at("report");
            plan.saved = plan.mark();
            plan.notice = "支援計画を保存しました。";
            plan.keepCards = swaps;
            plan.keepBatch = false;
        } else {
            keep();
        }
    } else if (action == "advice" && plan.isAssessed()) {
        if (!swaps) assess();
        const auto answer = api("POST", "advice", input);
        plan.cards = answer.body.at("cards");
        if (answer.error.empty() && plan.cards.items().empty()) plan.notice = "関連する判断カードは見つかりませんでした。";
        plan.keepForm = plan.keepReport = swaps;
        plan.keepCards = swaps && !answer.error.empty();
    } else {
        keep();
        if (plan.keepReport && reshaped) plan.keepCards = false;
    }
    if (!swaps) {
        if (plan.report.is_null() && plan.isAssessed()) assess();
        readProgress(plan);
    } else if (!plan.keepBatch) {
        readProgress(plan);
    }
    return show(plan);
}

portus::Reply handOver(Screen& screen) {
    const auto action = screen.field("do"), project = screen.field("project");
    Planning page(screen);
    const bool swaps = partial(screen);
    // Only the two parts of the hand-over change, so the plan is read again only for a whole page.
    auto plan = swaps ? Plan{page} : readPlan(page, project);
    if (swaps) {
        plan.project = project;
        plan.form.input = Json::object();
        plan.revision = numberIn(screen, "revision");
        plan.keepForm = plan.keepReport = plan.keepCards = true;
    }
    auto& batch = plan.batch;
    batch = {};
    const auto base = page.api("/terpsichore/execution");
    const auto read = [&](const std::string& target, Json& into) {
        auto answer = screen.get(target);
        if (answer.error.empty()) { into = std::move(answer.body); return; }
        if (batch.error.empty()) batch.error = answer.error;
        plan.status = answer.status;
    };
    if (action == "preview") {
        Json templates;
        read(inProject(base + "/preview", project), batch.preview);
        if (batch.error.empty()) read(base + "/templates", templates);
        if (batch.error.empty()) readProgress(plan);
        batch.templates = templates;
        if (!batch.error.empty()) batch.preview = {};
    } else if (action == "start") {
        const auto answer = screen.send("POST", base, Json::object({{"projectId", project}, {"callName", screen.field("callName")},
            {"planRevision", numberIn(screen, "planRevision")}, {"sourceFingerprint", screen.field("sourceFingerprint")}}));
        if (answer.error.empty()) {
            const auto& made = answer.body.at("execution");
            batch.progress = Json::object({{"execution", made}, {"remoteStatus", nullptr}, {"remainingTaskIds", made.at("taskIds")}});
        } else {
            // A lost answer is settled through the state before anything is sent again.
            batch.unresolved = true;
            batch.error = answer.error;
            plan.status = answer.status;
        }
    } else {
        readProgress(plan);
        batch.keepPreview = swaps && !batch.progress.is_null() && !underWay(batch.progress);
    }
    return show(plan);
}
}

Html guidancePart(Planning& page) {
    // A change of the backlog asks for this part among others. What the reader is writing here must survive that, and
    // every answer of this form reads the tasks anew. A change of the sprint asks without the first part of the page.
    const auto& screen = page.screen;
    if (partial(screen) && screen.wants("planning-musa")) return {};
    auto plan = readPlan(page, screen.field("uxProject"));
    return panel(plan);
}

void addGuidanceForms(Screens& screens) {
    screens.post("/tasks/planning/guidance", change);
    screens.post("/tasks/planning/guidance/execution", handOver);
}
}
