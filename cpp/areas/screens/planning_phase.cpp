// Domain: web-frontend
// The phase panel of the selected sprint: where it stands, the review notes, and the decision of a person.
//
// The panel is one form. Whatever button is pressed, everything typed comes along, so the server can answer with the
// newest state and the unfinished text together, and can refuse a decision while the review notes are unsaved.
//
// A decision carries a number made when the form was built. The API records each number once, so sending the same
// content again is safe. When no answer came, the form is `data-held`: nothing in it can change, and its only decision
// button sends the same number with the same content (ui.js, data-resend).
#include "planning.hpp"
#include "portus/crypto.hpp"
#include "portus/id.hpp"
#include "portus/text.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"

namespace actio::screens {
using portus::Json;
namespace {
constexpr const char* path = "/tasks/planning/phase";
constexpr std::string_view changed = "said-planning planning-musa planning-guidance planning-view planning-phase planning-sprint planning-reason planning-table";

struct Phase { std::string_view id, label, guidance, approval; };
constexpr std::array<Phase, 5> phases{{
    {"planning", "計画", "目標・対象・期間・容量を確認し、人間の承認で開始します。", "この計画を承認して実装を開始"},
    {"implementation", "実装", "対象バックログ全件の実装完了を待っています。途中の相談や保留もできます。", ""},
    {"acceptance", "受入確認", "実装が完了しました。人間による受入確認を待っています。未達の場合は同じスプリントへ差し戻してください。", "受入を承認して振り返りへ"},
    {"retrospective", "振り返り", "成果・未達・学び・改善を記録し、人間が内容を確定します。", "振り返りを確定して次計画へ"},
    {"next_planning", "次スプリント計画", "次の目標・対象・期間・容量を選び、人間が次スプリントの開始を承認します。", "現スプリントを終了し、表示の次計画を開始"}}};
constexpr std::array<Choice, 8> actionNames{{{"observe", "進捗確認"}, {"context", "確認内容を保存"}, {"approve", "承認"}, {"reject", "差し戻し"},
    {"hold", "保留"}, {"resume", "保留を解除"}, {"resubmit", "再提出"}, {"scrum_master_next_start", "次計画として開始"}}};
constexpr std::array<Choice, 4> deliveries{{{"pending", "Ccへ通知待ち"}, {"delivered", "Ccへ通知済み"}, {"failed", "Ccへの通知に失敗"},
    {"unknown", "Ccへの通知結果を確認中"}}};
constexpr std::array<Choice, 5> taskStates{{{"open", "未着手"}, {"in_progress", "実装中"}, {"blocked", "停止中"}, {"done", "実装完了"}, {"cancelled", "取消"}}};
constexpr std::array<Choice, 6> loopWarnings{{
    {"breaker_unavailable", "Concordia の許可を確認できないため、新規着手と次周回を保留しています。"},
    {"breaker_open", "Concordia が新規着手と次周回を遮断しています。"},
    {"phase_blocked", "スプリントの対象や次計画を確認してください。"},
    {"task_stalled", "着手を許可したタスクの更新が停滞しています。"},
    {"scope_changed", "着手を許可したタスクの取消または移動を検出しました。"},
    {"client_disabled", "dots の API クライアントが無効になりました。"}}};
constexpr std::array<Choice, 5> notices{{
    {"decided", "判断を記録しました。現在のフェーズと履歴を確認してください。"},
    {"context", "確認内容を保存しました。フェーズを進めるには、別途承認してください。"},
    {"found", "送信した判断の記録を確認しました。現在のフェーズと履歴を確認してください。"},
    {"read", "最新の状態を読み込みました。編集中の内容は保持しています。"},
    {"same", "確認内容に変更はありません。"}}};

std::string_view phaseLabel(std::string_view id) {
    const auto found = std::ranges::find(phases, id, &Phase::id);
    return found == phases.end() ? id : found->label;
}
template<std::size_t Size>
std::string labelOr(const std::array<Choice, Size>& choices, const std::string& value) {
    const auto label = labelOf(choices, value);
    return label.empty() ? value : std::string(label);
}

// A browser sends a line break in a text area as CR LF; the API and the page keep LF.
std::string lines(std::string text) {
    std::erase(text, '\r');
    return text;
}
std::string trimmed(const std::string& text) { return std::string(portus::ecma_trim(text)); }

// The review notes as saved, in a word: tells an edited form from one that only showed an older version.
std::string mark(const std::string& retrospective, const std::string& next) {
    return portus::hex(portus::sha256(next + '\n' + retrospective)).substr(0, 16);
}

// What this answer says besides the state.
struct Told {
    std::string error, loopError, masterError;
    std::string notice;
    bool held = false, discard = false;
};

struct Notes {
    std::string retrospective, next;
    bool dirty = false;
};

// Typed notes win over the saved ones only when the reader changed them.
Notes notesOf(const Planning& plan, const Json& view, bool discard) {
    Notes saved{lines(view.at("retrospective").as_string()), view.at("nextSprintId").as_string()};
    if (discard || !plan.has("notesMark")) return saved;
    Notes typed{lines(plan.screen.field("retrospective")), plan.screen.field("nextSprintId")};
    if (mark(typed.retrospective, typed.next) == plan.screen.field("notesMark")) return saved;
    typed.dirty = typed.retrospective != saved.retrospective || typed.next != saved.next;
    return typed;
}

std::string phaseApi(const Planning& plan, const std::string& sprint) {
    return plan.api("/sprints/" + portus::percent_encode_component(sprint) + "/phase");
}

// Only a conversation on Discord may be opened from here.
bool isDiscordThread(const std::string& address) {
    portus::Url url;
    return portus::parse_url(address, url) && portus::to_lower(address).starts_with("https://")
        && (url.host == "discord.com" || url.host == "discordapp.com") && url.target.starts_with("/channels/");
}

Html refreshButton(std::string_view label) { return html(R"(<button name="do" value="refresh">{}</button>)", label); }

Html evidence(Planning& plan, const Json& review, std::string_view prefix) {
    const auto& sprint = review.at("sprint");
    const auto& goal = sprint.at("goal").as_string();
    const auto& tasks = review.at("tasks").items();
    Html rows;
    for (const auto& task : tasks) {
        const auto& status = task.at("status").as_string();
        const auto& code = task.at("projectId").as_string();
        std::string project = code.empty() ? "プロジェクト未設定" : code;
        for (const auto& one : plan.projects().items()) if (one.at("code") == Json(code)) project = one.at("name").as_string();
        const auto& proof = task.at("completionEvidence").as_string();
        const auto text = [&](std::string_view name, std::string_view usual) {
            const auto& value = task.at(name).as_string();
            return value.empty() ? std::string(usual) : value;
        };
        rows += html(R"(<li><details id="{}-{}"><summary>{} — {} ／ {}</summary><p>{}</p><p><strong>確認条件</strong></p><pre>{}</pre>{}<p>見積 {} 分</p></details></li>)",
            prefix, task.at("id").as_string(), task.at("title").as_string(), labelOr(taskStates, status), project, text("description", "内容未設定"),
            text("requirements", "未設定"), !trimmed(proof).empty() ? html("<p><strong>完了の根拠</strong></p><pre>{}</pre>", proof)
                : status == "done" ? html("<p>完了の根拠は未記録</p>") : Html(), textOr(task.at("estimatedMinutes"), "未設定"));
    }
    return html(R"(<section class="sprint-phase-evidence"><h3>{}</h3><p><strong>目標</strong> {}</p><p>{} ～ {} ／容量 {} 分</p>
<p>全プロジェクトの対象 {} 件中、実装完了 {} 件</p>{}{}<ul class="sprint-phase-tasks">{}</ul></section>)",
        sprint.at("name").as_string(), goal.empty() ? "未設定" : std::string_view(goal), sprint.at("startsOn").as_string(), sprint.at("endsOn").as_string(),
        textOr(sprint.at("capacityMinutes"), "未設定"), tasks.size(),
        std::ranges::count_if(tasks, [](const Json& task) { return task.at("status") == Json("done"); }),
        review.at("complete").as_bool() ? Html() : html(R"(<p role="alert">対象全件を確認できていません。最新状態の取得が必要です。</p>)"),
        tasks.empty() ? html("<p>対象バックログがありません。計画画面でタスクを割り付けてください。</p>") : Html(), rows);
}

// A sprint that steers itself, through dots.
Html loopSection(Planning& plan, const Json& view, const Told& told) {
    const auto answer = plan.screen.get(plan.api("/autonomous-sprint"));
    const auto& error = told.loopError.empty() ? answer.error : told.loopError;
    const auto& any = answer.body.at("run");
    static const Json none;
    const auto& run = any.at("sprintId") == Json(plan.sprint) ? any : none;
    const bool manages = answer.body.at("canManage").as_bool();
    const bool offers = manages && any.is_null() && answer.error.empty() && view.at("sprint").at("status") == Json("planning");
    if (run.is_null() && error.empty() && !offers) return {};
    Html body;
    if (!run.is_null()) {
        const auto& progress = run.at("progress");
        const auto& warning = run.at("warning").as_string();
        const bool running = run.at("status") == Json("running"), claimed = !run.at("claimId").is_null();
        body = html(R"(<p role="status">{} ／ 第 {} 周 ／ 完了 {} / {} 件</p><p>停滞 {} 件、ブロック {} 件、取消 {} 件</p>{})",
            running ? "dots 管制で進行中" : "一時停止中", run.at("cycle").dump(), progress.at("done").dump(), progress.at("total").dump(),
            progress.at("stalledTaskIds").items().size(), progress.at("blocked").dump(), progress.at("cancelled").dump(),
            warning.empty() ? Html() : html(R"(<p role="alert">{}</p>)", labelOr(loopWarnings, warning)));
        if (manages) body += html(R"(<div class="planning-form"><input type="hidden" name="loopRevision" value="{}">
<label>操作の理由<textarea name="loopReason" maxlength="2000">
{}</textarea></label>{}<button name="do" value="{}">{}</button></div>)", run.at("revision").dump(), plan.screen.field("loopReason"),
            !running && claimed ? html("<p>作業者が着手許可を処理済みで、実行中の作業がないことを確認してから照合を記録してください。</p>") : Html(),
            running ? "pause" : claimed ? "reconcile" : "release", running ? "一時停止" : claimed ? "着手許可の照合を記録" : "手動運用に戻す");
    } else if (offers) {
        body = html(R"(<div class="planning-form"><label>dots の API クライアント ID<input name="loopClient" maxlength="200" value="{}"></label><button name="do" value="enroll">自律モードを有効にする</button></div>)",
            plan.screen.field("loopClient"));
    }
    return html(R"(<section class="sprint-phase-delivery" aria-label="自律スプリント"><h3>自律スプリント</h3>{}{}{}</section>)",
        error.empty() ? Html() : html(R"(<p role="alert">{}</p>)", error), refreshButton("自律スプリントの状態を確認"), body);
}

Html masterSection(Planning& plan, const Told& told) {
    const auto answer = plan.screen.get(plan.api("/scrum-master"));
    const auto& error = told.masterError.empty() ? answer.error : told.masterError;
    const auto& assignment = answer.body.at("assignment");
    const bool manages = answer.body.at("canManage").as_bool();
    if (error.empty() && assignment.is_null() && !manages) return {};
    const auto state = assignment.is_null() ? html("未割当です。各フェーズは人が判断します。")
        : html("Terpsichore が担当中（{}）。各フェーズの判断を AI が実行できます。",
            assignment.at("delegate") == Json("api-client") ? "指定した API クライアント" : "この PC の AI セッション");
    Html form;
    if (manages) form = !assignment.is_null() ? html(R"(<button name="do" value="master-remove">スクラムマスターの割当を外す</button>)")
        : html(R"(<div class="planning-form"><label>API クライアント ID（空欄ならこの PC の AI セッション）<input name="masterClient" maxlength="200" value="{}"></label><button name="do" value="master-assign">Terpsichore をスクラムマスターにする</button></div>)",
            plan.screen.field("masterClient"));
    return html(R"(<section class="sprint-phase-delivery" aria-label="スクラムマスター"><h3>スクラムマスター</h3>{}<p role="status">{}</p>{}{}</section>)",
        error.empty() ? Html() : html(R"(<p role="alert">{}</p>)", error), state, assignment.is_null() ? Html()
            : html("<p>保留すると、解除するまで AI は操作できません。人の結果が必要なタスクは人が完了にします。</p>"), form);
}

Html deliverySection(const Json& view) {
    const auto& delivery = view.at("delivery");
    const auto& address = delivery.at("threadUrl").as_string();
    const auto& failure = delivery.at("lastError").as_string();
    const bool known = isDiscordThread(address);
    return html(R"(<div class="sprint-phase-delivery"><p>{}</p>{}<p>各フェーズの相談は同じCcスレッドに残ります。会話だけでは承認されません。</p>{}{}</div>)",
        labelOf(deliveries, delivery.at("status").as_string()),
        known ? html(R"(<a class="button" href="{}" target="_blank" rel="noopener noreferrer">Ccで相談・判断する</a>)", Link(address)) : Html(),
        failure.empty() ? Html() : html(R"(<p role="alert">{}</p>)", failure),
        !address.empty() && !known ? html(R"(<p role="alert">Ccの会話リンクを確認できません。通知の状態を再確認してください。</p>)") : Html());
}

const Json* taskOf(const Json& view, const Json& id) {
    for (const auto& task : view.at("tasks").items()) if (task.at("id") == id) return &task;
    return nullptr;
}

Html reworkSection(const Json& view) {
    const auto& ids = view.at("state").at("reworkTaskIds").items();
    if (ids.empty()) return {};
    Html rows;
    for (const auto& id : ids) {
        const auto* task = taskOf(view, id);
        rows += html("<li>{}</li>", task ? task->at("title").as_string() : id.as_string() + "（現在の対象にありません）");
    }
    return html(R"(<div class="sprint-phase-rework"><h3>再提出が必要な対象</h3><ul>{}</ul><p>実装を修正し、対象全件の完了を確認してから理由を添えて再提出してください。</p></div>)", rows);
}

Html nextPlanSection(Planning& plan, const Json& view, const Notes& notes) {
    const auto& saved = view.at("nextPlan");
    const bool isSaved = !notes.next.empty() && saved.at("sprint").at("id") == Json(notes.next);
    auto choices = optionRow("", "まだ選ばない", notes.next);
    bool listed = notes.next.empty();
    Html candidates;
    for (const auto& sprint : plan.data().at("sprints").items()) {
        const auto& id = sprint.at("id").as_string();
        if (id == plan.sprint || sprint.at("status") != Json("planning")) continue;
        listed = listed || id == notes.next;
        candidates += optionRow(id, sprint.at("name").as_string() + "（" + sprint.at("startsOn").as_string() + " ～ " + sprint.at("endsOn").as_string() + "）", notes.next);
    }
    if (!listed) choices += optionRow(notes.next, "保存済みの計画（候補一覧から再確認してください）", notes.next);
    Html preview;
    if (isSaved) {
        preview = evidence(plan, saved, "phase-next");
    } else if (!notes.next.empty()) {
        const auto chosen = plan.screen.get(phaseApi(plan, notes.next));
        preview = html("<p>選択変更は未保存です。保存後に表示される目標・期間・容量・対象を確認して承認してください。</p>");
        preview += chosen.error.empty() ? evidence(plan, chosen.body, "phase-next") : html(R"(<p role="alert">{}</p>)", chosen.error);
    }
    // Choosing a plan asks for its contents at once, with everything typed so far.
    return html(R"(<section><label>次に開始する計画<select id="phase-next-sprint" name="nextSprintId" data-auto>{}{}</select></label>
<p>次計画は「スプリントを計画」で作成し、バックログを割り付けてから選択してください。作った計画が一覧に無いときは「最新状態を確認」を押してください。</p>{}</section>)", choices, candidates, preview);
}

Html notesSection(Planning& plan, const Json& view, const Notes& notes, bool editable, bool locked) {
    const auto& phase = view.at("state").at("phase").as_string();
    const bool later = phase == "retrospective" || phase == "next_planning";
    const auto saved = mark(lines(view.at("retrospective").as_string()), view.at("nextSprintId").as_string());
    if (!later && !notes.dirty && view.at("retrospective").as_string().empty() && view.at("nextSprintId").as_string().empty()) return {};
    Html save;
    if (editable) {
        save = html(R"(<label>内容を更新する理由<textarea name="notesReason" maxlength="4000">
{}</textarea></label><button name="do" value="context">確認内容を保存</button>)", plan.screen.field("notesReason"));
        if (notes.dirty) save += html(R"(<button name="do" value="discard">編集中の変更を取り消す</button>)");
    }
    return html(R"(<fieldset class="planning-form phase-notes" {}><h3>振り返りと次計画の確認内容</h3><input type="hidden" name="notesMark" value="{}">
<label>成果・未達・学び・改善<textarea name="retrospective" rows="5" maxlength="20000">
{}</textarea></label>{}{}{}</fieldset>)", disabled(locked), saved, notes.retrospective, nextPlanSection(plan, view, notes), save,
        notes.dirty ? html(R"(<p role="status">未保存の内容があります。保存して確認するまで、フェーズの判断は送信できません。</p>)") : Html());
}

struct Option { std::string_view id, label; };

std::vector<Option> optionsFor(const Json& state) {
    const auto& phase = state.at("phase").as_string();
    const bool held = state.at("held").as_bool();
    const auto known = std::ranges::find(phases, phase, &Phase::id);
    std::vector<Option> options;
    if (!held && known != phases.end() && !known->approval.empty()) options.push_back({"approve", known->approval});
    options.push_back({"reject", phase == "planning" ? "計画の修正を依頼" : "未達を同じスプリントの実装へ差し戻す"});
    options.push_back(held ? Option{"resume", "保留を解除する（承認はしない）"} : Option{"hold", "進行を保留する"});
    if (phase == "implementation" && !state.at("reworkTaskIds").items().empty() && !held) options.push_back({"resubmit", "修正した実装を受入確認へ再提出"});
    return options;
}

// Why an approval cannot be sent yet: a plan without its essentials, or notes that a later phase needs.
bool lacksContext(const Json& view) {
    const auto& phase = view.at("state").at("phase").as_string();
    const auto& sprint = view.at("sprint");
    const auto& next = view.at("nextPlan");
    if (phase == "planning") return !view.at("complete").as_bool() || view.at("tasks").items().empty()
        || trimmed(sprint.at("goal").as_string()).empty() || sprint.at("capacityMinutes").as_number() == 0;
    if (phase == "retrospective") return trimmed(view.at("retrospective").as_string()).empty();
    if (phase == "next_planning") return !next.at("complete").as_bool() || next.at("tasks").items().empty()
        || next.at("sprint").at("status") != Json("planning");
    return false;
}

bool lacksRework(const Json& view) {
    const auto& tasks = view.at("tasks").items();
    return !view.at("complete").as_bool() || tasks.empty()
        || std::ranges::any_of(tasks, [](const Json& task) { return task.at("status") != Json("done"); })
        || std::ranges::any_of(view.at("state").at("reworkTaskIds").items(), [&](const Json& id) { return !taskOf(view, id); });
}

// Every button is on the page; CSS shows the one that belongs to the chosen decision.
Html decisionSection(Planning& plan, const Json& view, const Notes& notes, bool locked) {
    const auto& state = view.at("state");
    const auto revision = state.at("revision").dump();
    // A choice was made for one version. After a change it has to be made again.
    const auto chosen = plan.screen.field("expectedRevision") == revision ? plan.screen.field("decision") : std::string();
    const bool noContext = lacksContext(view), noRework = lacksRework(view), picks = state.at("phase") != Json("planning");
    auto choices = optionRow("", "判断を選択", chosen);
    Html buttons;
    for (const auto& [id, label] : optionsFor(state)) {
        choices += optionRow(id, label, chosen);
        buttons += html(R"(<button class="for-{}" name="do" value="decide" data-keep {}>{} — 確定</button>)", id,
            disabled((id == "approve" && noContext) || (id == "resubmit" && noRework)), label);
    }
    Html targets;
    if (picks) {
        const auto ticked = plan.sent("target");
        for (const auto& task : view.at("tasks").items()) {
            const auto& id = task.at("id").as_string();
            targets += html(R"(<label class="sprint-phase-checkbox"><input type="checkbox" name="target" value="{}" {}>{}</label>)",
                id, checked(std::ranges::find(ticked, id) != ticked.end()), task.at("title").as_string());
        }
        targets = html(R"(<fieldset class="for-reject"><legend>未達の対象（1件以上）</legend><input type="hidden" name="picks" value="1">{}<p>差し戻しても期数・期間は進みません。次スプリントも開始しません。</p></fieldset>)", targets);
    }
    return html(R"(<section class="planning-form phase-decision"><h3>この版に対する人間の判断</h3>
<fieldset {}><legend>確認する版 {}</legend>
<label>判断<select name="decision">{}</select></label>{}
<label>判断の理由<textarea name="reason" maxlength="4000">
{}</textarea></label>{}{}
<button class="for-none" disabled>判断を選択してください</button>{}</fieldset></section>)",
        disabled(locked || notes.dirty), revision, choices, targets,
        lines(plan.screen.field("reason")),
        noContext ? html(R"(<p class="for-approve">計画の目標・容量・対象、または振り返りの必須内容を保存し、対象を確認してください。</p>)") : Html(),
        noRework ? html(R"(<p class="for-resubmit">差し戻した対象を含む全件の実装完了が必要です。</p>)") : Html(), buttons);
}

// Shown when a decision may or may not have arrived. Built on every page, so the browser can show it by itself when
// the network fails; then the locked form above still says what was sent.
Html heldSection(const Planning& plan, bool held) {
    Html content;
    if (held) {
        const auto value = [&](std::string_view name) { return plan.screen.field(name); };
        content = html(R"(<p>{} ／確認する版 {}</p><p>{}</p>)", labelOr(actionNames, value("decision")), value("expectedRevision"), lines(value("reason")));
        for (const std::string_view name : {"once", "expectedRevision", "sourceFingerprint", "decision", "reason"})
            content += html(R"(<input type="hidden" name="{}" value="{}">)", name, value(name));
        for (const auto& target : plan.sent("target")) content += html(R"(<input type="hidden" name="target" value="{}">)", target);
        content += html(R"(<input type="hidden" name="held" value="1">)");
    }
    return html(R"(<section class="sprint-phase-pending" aria-label="結果未確認の判断"><h3>送信した判断の結果を確認してください</h3>{}
<p>判断が届いたか確認できません。新しい判断は送信できません。同じ内容の再送は一度の判断として扱われます。</p>
<button name="do" value="decide">同じ判断の結果を確認・再送</button></section>)", content);
}

Html historySection(const Json& view) {
    const auto& rows = view.at("history").items();
    Html all;
    for (const auto& row : rows) {
        const auto& actor = row.at("actorId").as_string();
        all += html("<li><p>{} ／ {} → {}（版 {}）</p><p>{}</p><p>{}</p></li>", row.at("createdAt").as_string(), labelOr(actionNames, row.at("action").as_string()),
            phaseLabel(row.at("phase").as_string()), row.at("revision").dump(), row.at("reason").as_string(),
            actor.empty() ? "進捗の自動確認" : actor.starts_with("autonomous-sprint:") ? "自律モード"
                : actor.starts_with("scrum-master:") ? "スクラムマスター (Terpsichore)" : "人間の判断");
    }
    return html(R"(<details id="phase-history"><summary>フェーズと判断の履歴（{}件）</summary><ol class="sprint-phase-history">{}</ol></details>)", rows.size(), all);
}

bool recorded(const Json& view, const std::string& number) {
    return !number.empty() && std::ranges::any_of(view.at("history").items(), [&](const Json& row) {
        const auto& id = row.at("eventId").as_string();
        return id == number || id == "ui:" + number;
    });
}

// Whether the page would lose something typed, notes aside, if it loaded again.
bool unfinished(const Planning& plan) {
    return std::ranges::any_of(std::array{"reason", "notesReason", "loopReason", "loopClient", "masterClient"},
        [&](const char* name) { return !plan.screen.field(name).empty(); });
}

Html frame(const Planning& plan, bool held, bool typed, const Html& body) {
    const auto key = "decision:" + plan.screen.call.principal.id + ':' + plan.team + ':' + plan.sprint;
    return html(R"(<div id="planning-phase"><form class="card sprint-phase-panel" aria-label="スプリントの進行と人間の判断" method="post" action="/tasks/planning/phase" data-draft="{}" data-resend="{}" data-swap="{}" {}>{}{}</form></div>)",
        typed ? "typed" : "", key, changed, Flag("data-held")(held), sprintFields(plan), body);
}

Html panel(Planning& plan, Told told) {
    const auto answer = plan.screen.get(phaseApi(plan, plan.sprint));
    if (!answer.error.empty()) return frame(plan, told.held, unfinished(plan), html(R"(<h2>スプリントの進行と人間の判断</h2><p role="alert">{}</p>{}{})",
        told.error.empty() ? answer.error : told.error, refreshButton("最新状態を読み込む"), heldSection(plan, told.held)));
    const auto& view = answer.body;
    const auto& state = view.at("state");
    if (told.held && recorded(view, plan.screen.field("once"))) {
        told.held = false;
        told.error.clear();
        told.notice = labelOf(notices, "found");
    }
    const bool closed = view.at("sprint").at("status") == Json("closed"), autonomous = view.at("autonomous").as_bool();
    const bool stopped = state.at("held").as_bool(), decides = view.at("allowedToDecide").as_bool();
    const bool editable = decides && !closed, locked = told.held || !editable;
    const auto notes = notesOf(plan, view, told.discard);
    const auto& phase = state.at("phase").as_string();
    const auto known = std::ranges::find(phases, phase, &Phase::id);
    Html steps;
    for (const auto& one : phases)
        steps += !closed && one.id == phase ? html(R"(<li aria-current="step">{}</li>)", one.label) : html("<li>{}</li>", one.label);
    auto body = html(R"(<header><h2>スプリントの進行と人間の判断</h2>{}</header><ol class="sprint-phase-steps" aria-label="スプリントのフェーズ">{}</ol>
<p role="status"><strong>{}{}</strong> ／確認する版 {}</p>)", refreshButton("最新状態を確認"), steps,
        closed ? "このスプリントは終了しました" : phaseLabel(phase), !closed && stopped ? "（保留中）" : "", state.at("revision").dump());
    if (!closed && !autonomous) body += html("<p>{}</p>", stopped ? "進行は保留中です。再開するには明示的に保留を解除してください。"
        : known == phases.end() ? std::string_view() : known->guidance);
    if (!closed) body += html(R"(<fieldset class="plain" {}>{}{}</fieldset>)", disabled(told.held), loopSection(plan, view, told), masterSection(plan, told));
    if (!told.error.empty()) body += html(R"(<p role="alert">{}</p>)", told.error);
    // The word about an earlier success goes away when a later sending gets no answer.
    if (!told.notice.empty()) body += html(R"(<p role="status" class="phase-notice">{}</p>)", told.notice);
    if (!autonomous) body += deliverySection(view);
    body += evidence(plan, view, "phase-task");
    body += reworkSection(view);
    body += notesSection(plan, view, notes, editable, locked);
    if (!decides && !autonomous && !closed) body += html("<p>人間のCernereアカウントでログインして判断してください。このチームの判断権限も必要です。Ccの相談スレッドからも確認できます。</p>");
    if (editable || told.held) body += heldSection(plan, told.held);
    // What a decision or a note is about: this version, and the number of the next decision. While a sending is open,
    // heldSection holds these fields as they were sent.
    if (editable && !told.held) body += html(R"(<input type="hidden" name="expectedRevision" value="{}"><input type="hidden" name="sourceFingerprint" value="{}"><input type="hidden" name="once" value="{}">)",
        state.at("revision").dump(), state.at("sourceFingerprint").as_string(), portus::uuidv4());
    if (editable) body += decisionSection(plan, view, notes, locked);
    body += historySection(view);
    return frame(plan, told.held, notes.dirty || unfinished(plan), body);
}

// ---- The buttons ----

portus::Reply answerWith(Planning& plan, Told told, int status = 200) {
    plan.status = status;
    plan.only({"planning-phase"});
    plan.phasePanel = panel(plan, std::move(told));
    return showPlanning(plan);
}

portus::Reply saveNotes(Planning& plan) {
    auto& screen = plan.screen;
    const auto reason = trimmed(lines(screen.field("notesReason")));
    if (reason.empty()) return answerWith(plan, {.error = "内容を更新する理由を入力してください。"}, 400);
    if (!plan.has("notesMark")) return answerWith(plan, {.notice = std::string(labelOf(notices, "same"))});
    const auto next = screen.field("nextSprintId");
    const auto answer = screen.send("PUT", phaseApi(plan, plan.sprint) + "/context", Json::object({
        {"expectedRevision", numberOf(screen.field("expectedRevision"))}, {"sourceFingerprint", screen.field("sourceFingerprint")},
        {"retrospective", lines(screen.field("retrospective"))}, {"nextSprintId", next.empty() ? Json() : Json(next)}, {"reason", reason}}));
    if (answer.error.empty()) return Screen::go(withQuery(plan.address(), "notice", "context"));
    return answerWith(plan, {.error = answer.error + "。内容は保持しています。最新状態を確認してから操作してください。"}, answer.status);
}

portus::Reply decide(Planning& plan) {
    auto& screen = plan.screen;
    const bool again = plan.has("held");
    const auto action = screen.field("decision"), reason = trimmed(lines(screen.field("reason")));
    const auto targets = plan.sent("target");
    if (!again) {
        const bool edited = plan.has("notesMark") && mark(lines(screen.field("retrospective")), screen.field("nextSprintId")) != screen.field("notesMark");
        if (edited) return answerWith(plan, {.error = "未保存の内容があります。保存して確認するまで、フェーズの判断は送信できません。"}, 400);
        if (action.empty()) return answerWith(plan, {.error = "判断を選択してください。"}, 400);
        if (reason.empty()) return answerWith(plan, {.error = "判断の理由を入力してください。"}, 400);
        if (action == "reject" && plan.has("picks") && targets.empty()) return answerWith(plan, {.error = "未達の対象を 1 件以上選んでください。"}, 400);
    }
    auto input = Json::object({{"action", action}, {"reason", reason}, {"eventId", screen.field("once")},
        {"expectedRevision", numberOf(screen.field("expectedRevision"))}, {"sourceFingerprint", screen.field("sourceFingerprint")}});
    if (action == "reject" && !targets.empty()) {
        auto ids = Json::array();
        for (const auto& id : targets) ids.push_back(id);
        input.set("taskIds", std::move(ids));
    }
    const auto answer = screen.send("POST", phaseApi(plan, plan.sprint) + "/decisions", input);
    if (answer.error.empty()) return Screen::go(withQuery(plan.address(), "notice", "decided"));
    // Refused means nothing was recorded, so the next try is a new decision. Anything else may have been recorded.
    if (answer.status < 500) return answerWith(plan, {.error = answer.error + "。最新状態を確認してから判断し直してください。"}, answer.status);
    return answerWith(plan, {.error = answer.error, .held = true}, answer.status);
}

portus::Reply steerLoop(Planning& plan, const std::string& action) {
    auto& screen = plan.screen;
    const auto base = plan.api("/autonomous-sprint");
    const auto client = trimmed(screen.field("loopClient")), reason = trimmed(lines(screen.field("loopReason")));
    if (action == "enroll" ? client.empty() : reason.empty())
        return answerWith(plan, {.loopError = action == "enroll" ? "dots の API クライアント ID を入力してください。" : "操作の理由を入力してください。"}, 400);
    const auto answer = action == "enroll"
        ? screen.send("POST", base, Json::object({{"sprintId", plan.sprint}, {"clientId", client}}))
        : screen.send("POST", base + '/' + portus::percent_encode_component(plan.sprint) + '/' + action,
              Json::object({{"expectedRevision", numberOf(screen.field("loopRevision"))}, {"reason", reason}}));
    if (!answer.error.empty()) return answerWith(plan, {.loopError = answer.error}, answer.status);
    return answerWith(plan, {.notice = std::string(labelOf(notices, "read"))});
}

portus::Reply changeMaster(Planning& plan, bool assigns) {
    const auto client = trimmed(plan.screen.field("masterClient"));
    const auto answer = assigns ? plan.screen.send("PUT", plan.api("/scrum-master"), Json::object({{"clientId", client.empty() ? Json() : Json(client)}}))
                                : plan.screen.send("DELETE", plan.api("/scrum-master"), Json::object());
    if (!answer.error.empty()) return answerWith(plan, {.masterError = answer.error}, answer.status);
    return answerWith(plan, {.notice = std::string(labelOf(notices, "read"))});
}

portus::Reply press(Screen& screen) {
    Planning plan(screen);
    const auto pressed = screen.field("do");
    if (pressed == "context") return saveNotes(plan);
    if (pressed == "decide") return decide(plan);
    if (pressed == "enroll" || pressed == "pause" || pressed == "reconcile" || pressed == "release") return steerLoop(plan, pressed);
    if (pressed == "master-assign" || pressed == "master-remove") return changeMaster(plan, pressed == "master-assign");
    return answerWith(plan, {.notice = pressed == "refresh" ? std::string(labelOf(notices, "read")) : "",
                             .held = plan.has("held"), .discard = pressed == "discard"});
}
}

Html phasePart(Planning& plan) {
    if (plan.phasePanel) return *plan.phasePanel;
    if (plan.sprintRow().is_null()) return html(R"(<div id="planning-phase"></div>)");
    return panel(plan, {.notice = std::string(labelOf(notices, plan.screen.field("notice")))});
}

void addPhaseForms(Screens& screens) { screens.post(path, press); }
}
