// Domain: web-frontend
// The AI members of a team, and the choice of a responsible person that several forms share.
#include "planning.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens {
using portus::Json;
namespace {
bool isAi(const Json& member) { return member.at("kind") == Json("ai"); }

portus::Reply change(Screen& screen, const char* method) {
    Planning plan(screen);
    const auto typed = screen.field("callName");
    const std::string name(portus::ecma_trim(typed));
    if (name.empty()) return finishPlanning(plan, "ai", "planning-ai", {{}, "委託テンプレートの呼び出し名を入力してください", 400});
    return finishPlanning(plan, "ai", "planning-ai", screen.send(method, plan.teamApi("/ai-members/") + portus::percent_encode_component(name), Json::object()));
}
}

Html assigneeOptions(Planning& plan, std::string_view groupId, std::string_view chosen) {
    auto people = optionRow("", "選択", chosen);
    Html ai;
    for (const auto& member : plan.members().items()) {
        const auto& id = member.at("userId").as_string();
        if (isAi(member)) ai += optionRow(id, "AI: " + textOr(member.at("callName"), id), chosen);
        else people += optionRow(id, id, chosen);
    }
    return html(R"({}<optgroup id="{}" label="AI メンバー" {}>{}</optgroup>)", people, groupId, hidden(ai.empty()), ai);
}

Html aiMembersPart(Planning& plan) {
    Html rows;
    std::size_t count = 0;
    for (const auto& member : plan.members().items()) {
        if (!isAi(member)) continue;
        ++count;
        const auto& name = member.at("callName").as_string();
        rows += html(R"(<li>AI: {} <button class="small" form="ai-remove" name="callName" value="{}">削除</button></li>)", name, name);
    }
    return html(R"html(<div id="planning-ai"><details id="ai-members" {}><summary>チーム設定: AI メンバー（{}）</summary>
<p>Concordia の委託テンプレートを AI メンバーとして登録すると、タスクの担当者（責任者）に選べます。
スプリントのフェーズ承認や受入承認は AI メンバーには行えません。</p>
{}{}<ul>{}</ul>
<form id="ai-remove" method="post" action="/tasks/planning/ai-members/remove" data-swap="planning-ai task-ai-members">{}</form>
<form class="planning-form" method="post" action="/tasks/planning/ai-members" data-draft data-swap="planning-ai task-ai-members">{}
<label>委託テンプレートの呼び出し名<input name="callName" required placeholder="例: fable" pattern="{}" value="{}"></label>
<button>AI メンバーを追加</button></form></details></div>)html", open(plan.refused("ai")), count, plan.slot("ai"),
        count ? Html() : html("<p>AI メンバーは登録されていません。</p>"), rows, planningFields(plan), planningFields(plan),
        R"([A-Za-z0-9._\/@\-]{1,120})", plan.typed("ai", "callName"));
}

void addMemberForms(Screens& screens) {
    screens.post("/tasks/planning/ai-members", [](Screen& screen) { return change(screen, "PUT"); });
    screens.post("/tasks/planning/ai-members/remove", [](Screen& screen) { return change(screen, "DELETE"); });
}
}
