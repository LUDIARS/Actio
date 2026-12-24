// Domain: web-frontend
#include "planning_guidance_report.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>

namespace actio::screens {
namespace {
using portus::Json;

std::string_view word(const Json& state) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 16> words{{{"undefined", "未定義"}, {"pending", "未達成"},
        {"achieved", "達成"}, {"needs_definition", "定義不足"}, {"blocked", "待ちあり"}, {"in_progress", "進行中"}, {"verify", "体験を確認"},
        {"ready", "着手候補"}, {"refine", "定義を補う"}, {"done", "タスク完了"}, {"cancelled", "取消"}, {"unknown", "判断材料不足"},
        {"on_track", "容量内"}, {"at_risk", "要調整"}, {"complete", "タスク完了"}, {"closed", "終了"}}};
    const auto found = std::ranges::find(words, std::string_view(state.as_string()), [](const auto& entry) { return entry.first; });
    return found == words.end() ? std::string_view() : found->second;
}

Html listOf(const Json& lines) {
    Html all;
    for (const auto& line : lines.items()) all += html("<li>{}</li>", line.as_string());
    return all;
}

std::string gapsOf(const Json& lines) {
    std::string all;
    for (const auto& line : lines.items()) all += (all.empty() ? "" : "・") + line.as_string();
    return all;
}

std::string number(const Json& value, std::string_view otherwise) { return value.is_number() ? value.dump() : std::string(otherwise); }
}

Html guidanceReport(const Json& report) {
    const auto& backlog = report.at("backlog").items();
    const auto titleOf = [&](const std::string& id) {
        const auto found = std::ranges::find_if(backlog, [&](const Json& task) { return task.at("taskId").as_string() == id; });
        return found == backlog.end() ? id : found->at("title").as_string();
    };
    Html points, sprints, candidates, tasks, more;
    for (const auto& point : report.at("checkpoints").items()) {
        Html missing;
        for (const auto& line : point.at("missing").items()) missing += html("<p>{}</p>", line.as_string());
        points += html("<li><strong>{}: {}</strong><p>{}</p>{}</li>", point.at("title").as_string(), word(point.at("state")), point.at("nextAction").as_string(), missing);
    }
    for (const auto& sprint : report.at("sprints").items()) {
        Html findings;
        for (const auto& finding : sprint.at("findings").items()) {
            const auto& task = finding.at("taskId").as_string();
            findings += html("<li>{}{} → {}</li>", task.empty() ? "" : titleOf(task) + ": ", finding.at("reason").as_string(), finding.at("nextAction").as_string());
        }
        sprints += html("<section><h4>{}: {}</h4><p>完了 {} / 残 {} / 取消 {}。見積残作業 {} 分（見積不明 {} 件）、残容量 {} 分。</p><ul>{}</ul></section>",
            sprint.at("name").as_string(), word(sprint.at("state")), number(sprint.at("completed"), ""), number(sprint.at("pending"), ""),
            number(sprint.at("cancelled"), ""), number(sprint.at("remainingMinutes"), ""), number(sprint.at("unknownEstimates"), ""),
            number(sprint.at("remainingCapacityMinutes"), "不明"), findings);
    }
    if (sprints.empty()) sprints = html("<p>対象スプリントがありません。</p>");
    for (const auto& id : report.at("candidateTaskIds").items()) candidates += html("<li>{}</li>", titleOf(id.as_string()));
    for (const auto& task : backlog) {
        Html notes;
        if (const auto gaps = gapsOf(task.at("gaps")); !gaps.empty()) notes += html("<p>不足: {}</p>", gaps);
        for (const auto& blocker : task.at("blockers").items()) notes += html("<p>{} → {}</p>", blocker.at("reason").as_string(), blocker.at("nextAction").as_string());
        if (task.at("splitSuggested").as_bool()) notes += html("<p>受入条件が多いため、利用者が確認できる小さな単位への分割を検討してください。</p>");
        tasks += html(R"(<section><h4>{}: {}</h4>{}<details><summary>要件の原案</summary><pre>
{}</pre></details></section>)", task.at("title").as_string(), word(task.at("state")), notes, task.at("definitionDraft").as_string());
    }
    if (const auto gaps = gapsOf(report.at("goalGaps")); !gaps.empty()) more = html("<p>ゴールの不足: {}</p>", gaps);
    const auto lessons = report.at("retroLessons").items().empty() ? Html() : html("<h3>次回への改善案</h3><ul>{}</ul>", listOf(report.at("retroLessons")));
    return html(R"(<p>暫定完成: <strong>{}</strong> ／ UXゴール: <strong>{}</strong></p>{}
<h3>次にすること</h3><ol>{}</ol>
<h3>到達点</h3><ol>{}</ol>
<h3>スプリントの進行</h3>{}
<h3>着手候補の順序</h3><ol>{}</ol>
<details id="guidance-backlog"><summary>バックログの定義と阻害事項</summary>{}</details>
<h3>今回残す課題</h3><ul>{}</ul>{})", word(report.at("provisionalState")), word(report.at("uxState")), more, listOf(report.at("nextActions")), points,
        sprints, candidates, tasks, listOf(report.at("deferred")), lessons);
}

Html guidanceCards(const Json& cards) {
    Html all;
    for (const auto& card : cards.items())
        all += html("<blockquote><p>{}</p><p>{}</p><small>Genius {} ／ 出典: {} ／ 確信度 {}%</small></blockquote>", card.at("judgment").as_string(),
            card.at("rationale").as_string(), card.at("id").as_string(), card.at("sourceRef").as_string(), std::lround(card.at("confidence").as_number() * 100));
    return all.empty() ? all : html("<h3>過去の判断からの参考</h3><p>今回への適用は根拠と照合してください。</p>{}", all);
}
}
