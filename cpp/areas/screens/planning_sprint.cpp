// Domain: web-frontend
// The card of the selected sprint, the form that changes its dates, and the form that plans a new one.
#include "planning.hpp"
#include "portus/util.hpp"

namespace actio::screens {
using portus::Json;
namespace {
constexpr std::string_view changed = "planning-musa planning-guidance planning-view planning-sprint planning-reason planning-table";
constexpr std::array<Choice, 4> outlooks{{{"unknown", "見積・容量が未設定のため予測できません"}, {"within", "見積は締め切り内です"},
    {"buffer", "バッファを使う見込みです。締め切りを調整してください"},
    {"reschedule", "バッファ上限を超える見込みです。リスケしてください"}}};

std::string sprintPath(const Planning& plan) { return "/sprints/" + portus::percent_encode_component(plan.sprint); }

// Which fields an action needs is decided by CSS from the chosen option, so none of those fields can be `required`:
// a hidden empty one would hold the form back without a word.
Html adjustForm(Planning& plan, const Json& sprint) {
    const auto typed = [&](std::string_view name, std::string_view field) { return plan.typed("adjust", name, textOr(sprint.at(field), "")); };
    const auto action = plan.typed("adjust", "change", "extend");
    return html(R"html(<form class="planning-form sprint-adjust" method="post" action="/tasks/planning/adjust" data-draft data-swap="{}">{}
<input type="hidden" name="revision" value="{}">
<label>操作<select name="change">{}{}{}</select></label>
<label class="for-goal">目標<textarea name="goal" maxlength="5000">
{}</textarea></label>
<label class="for-reschedule">開始日<input name="startsOn" type="date" value="{}" {}></label>
<label class="for-dates">新しい締め切り<input name="endsOn" type="date" value="{}"></label>
<label class="for-reschedule">新しいバッファ上限<input name="bufferEndsOn" type="date" value="{}"></label>
<label class="for-reschedule">周期（日）<input name="cadenceDays" type="number" min="1" max="366" value="{}"></label>
<label class="for-reschedule">1周期の容量（分・任意）<input name="capacityMinutes" type="number" min="1" value="{}"></label>
<label>判断・変更理由<textarea name="reason" required>
{}</textarea></label>{}
<button>確定</button></form>)html", changed, sprintFields(plan), sprint.at("revision").dump(), optionRow("extend", "バッファ内で延長", action),
        optionRow("reschedule", "リスケ", action), optionRow("update_goal", "目標を更新", action), typed("goal", "goal"),
        typed("startsOn", "startsOn"), Flag("readonly")(sprint.at("status") == Json("active")), typed("endsOn", "endsOn"),
        typed("bufferEndsOn", "bufferEndsOn"), typed("cadenceDays", "cadenceDays"), typed("capacityMinutes", "capacityMinutes"),
        plan.typed("adjust", "reason"), plan.slot("adjust"));
}

portus::Reply adjust(Screen& screen) {
    Planning plan(screen);
    const auto action = screen.field("change");
    auto input = Json::object({{"action", action}, {"revision", numberOf(screen.field("revision"))}, {"reason", screen.field("reason")}});
    if (action == "update_goal") input.set("goal", screen.field("goal"));
    if (action == "extend" || action == "reschedule") input.set("endsOn", screen.field("endsOn"));
    if (action == "reschedule") {
        input.set("startsOn", screen.field("startsOn"));
        input.set("bufferEndsOn", screen.field("bufferEndsOn"));
        input.set("cadenceDays", numberOf(screen.field("cadenceDays")));
        input.set("capacityMinutes", numberOf(screen.field("capacityMinutes")));
    }
    return finishPlanning(plan, "adjust", "planning-sprint", screen.send("PATCH", plan.api(sprintPath(plan)), input));
}

portus::Reply create(Screen& screen) {
    Planning plan(screen);
    return finishPlanning(plan, "sprint", "planning-new-sprint", screen.send("POST", plan.api("/sprints"), Json::object({
        {"name", screen.field("name")}, {"goal", screen.field("goal")}, {"cadenceDays", numberOf(screen.field("cadenceDays"))},
        {"startsOn", screen.field("startsOn")}, {"endsOn", screen.field("endsOn")}, {"bufferEndsOn", screen.field("bufferEndsOn")},
        {"capacityMinutes", numberOf(screen.field("capacityMinutes"))}})));
}

portus::Reply history(Screen& screen) {
    const Planning plan(screen);
    const auto answer = screen.get(plan.api(sprintPath(plan) + "/history"));
    auto rows = answer.error.empty() ? Html() : html(R"(<p role="alert">{}</p>)", answer.error);
    for (const auto& change : answer.body.at("changes").items())
        rows += html("<details><summary>{} {}: {}</summary><p>判断者 {}</p><pre>{}</pre><pre>{}</pre></details>", change.at("createdAt").as_string(),
            change.at("kind").as_string(), change.at("reason").as_string(), change.at("actorId").as_string(),
            change.at("beforeJson").as_string(), change.at("afterJson").as_string());
    return portus::html(rows.str(), answer.status, {{"Cache-Control", "no-store"}});
}
}

Html sprintParts(Planning& plan) {
    const auto& sprint = plan.sprintRow();
    if (sprint.is_null()) return html(R"(<div id="planning-sprint"></div>)");
    const auto text = [&](std::string_view name) -> const std::string& { return sprint.at(name).as_string(); };
    const auto& impact = sprint.at("impact");
    const auto& projected = impact.at("projectedEndsOn").as_string();
    const auto overdue = impact.at("overdueTaskIds").items().size();
    return html(R"html(<div id="planning-sprint"><section class="card">
<h2>{}</h2><p>{}</p>
<p>{} ～ {} ／周期 {} 日 ／当初締め切り {} ／バッファ上限 {}</p>
<p>未完了の見積 {} 分 ／容量 {} 分</p>
<p role="status">{}{}</p>
{}{}<details id="sprint-history" data-src="/tasks/planning/history?teamId={}&sprintId={}"><summary class="button">日程・割付の変更履歴</summary><div data-body><p>読み込み中...</p></div></details>
</section></div>)html", text("name"), text("goal"), text("startsOn"), text("endsOn"), textOr(sprint.at("cadenceDays"), ""), text("originalEndsOn"),
        text("bufferEndsOn"), textOr(impact.at("estimatedMinutes"), "0"), textOr(sprint.at("capacityMinutes"), "未設定"),
        labelOf(outlooks, impact.at("state").as_string()), projected.empty() ? Html() : html("（容量に基づく目安: {}）", projected),
        overdue ? html("<p>タスク個別の締め切りを再確認: {} 件</p>", overdue) : Html(),
        plan.canEdit() && sprint.at("status") != Json("closed") ? adjustForm(plan, sprint) : Html(), plan.team, plan.sprint);
}

Html newSprintPart(Planning& plan) {
    const auto typed = [&](std::string_view name) { return plan.typed("sprint", name); };
    return html(R"html(<div id="planning-new-sprint"><details id="new-sprint" {}><summary>スプリントを計画</summary>
<form class="planning-form" method="post" action="/tasks/planning/sprints" data-draft data-swap="planning-new-sprint {}">{}
<label>名前<input name="name" required maxlength="200" value="{}"></label>
<label>目標<textarea name="goal">
{}</textarea></label>
<label>周期（日）<input name="cadenceDays" type="number" min="1" max="366" required value="{}"></label>
<label>開始日<input name="startsOn" type="date" required value="{}"></label>
<label>締め切り<input name="endsOn" type="date" required value="{}"></label>
<label>バッファ上限<input name="bufferEndsOn" type="date" required value="{}"></label>
<label>1周期の容量（分・任意）<input name="capacityMinutes" type="number" min="1" value="{}"></label>
<p>下書きとして保存できます。開始の承認には、目標・容量・対象バックログが必要です。</p>{}
<button>計画を保存</button></form></details></div>)html", open(plan.refused("sprint")), changed, planningFields(plan), typed("name"), typed("goal"),
        typed("cadenceDays"), typed("startsOn"), typed("endsOn"), typed("bufferEndsOn"), typed("capacityMinutes"), plan.slot("sprint"));
}

void addSprintForms(Screens& screens) {
    screens.get("/tasks/planning/history", history);
    screens.post("/tasks/planning/sprints", create);
    screens.post("/tasks/planning/adjust", adjust);
}
}
