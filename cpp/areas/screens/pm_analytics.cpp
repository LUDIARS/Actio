// Domain: web-frontend
// /pm/{id}/analytics: progress, critical path, tasks worth splitting, and the forecast of open bugs.
#include <algorithm>
#include "pm.hpp"

namespace actio::screens::pm {
namespace {
constexpr std::array<Word, 4> tabs{{{"progress", "進捗"}, {"critical", "クリティカルパス"}, {"decomposition", "タスク分解"}, {"gompertz", "バグ収束"}}};

Html figure(std::string_view label, const std::string& value) {
    return html(R"(<div class="card pm-figure"><div>{}</div><div>{}</div></div>)", value, label);
}

Html progress(const Json& report) {
    const auto done = percent(report.at("completionRate"));
    const auto& date = report.at("projectedCompletionDate");
    Html counts;
    for (const auto& [status, count] : report.at("tasksByStatus").members())
        counts += html(R"(<div class="pm-count"><div>{}</div><div>{}</div></div>)", count.dump(), wordFor(statuses, Json(status)));
    return html(R"(<div class="pm-figures">{}{}{}{}</div>
<div class="card pm-report"><h4>プロジェクト進捗</h4><progress max="100" value="{}" aria-label="完了率">{}%</progress><h4>ステータス別</h4><div class="pm-counts">{}</div></div>)",
        figure("総タスク数", report.at("totalTasks").dump()), figure("完了タスク", report.at("completedTasks").dump()),
        figure("完了率", std::to_string(done) + "%"), figure("予測完了日", date.is_null() ? "予測不可 (完了実績なし)" : date.as_string()), done, done, counts);
}

Html criticalPath(const Json& result) {
    static constexpr std::array<Word, 4> risks{{{"low", "低リスク"}, {"medium", "中リスク"}, {"high", "高リスク"}, {"critical", "重大リスク"}}};
    Html nodes;
    for (const auto& node : result.at("path").items())
        nodes += html(R"(<li><div class="pm-strong">{}</div><div class="pm-muted">{} · {}日 · {}</div></li>)", node.at("title").as_string(),
            node.at("assignee").as_string(), node.at("estimatedDays").dump(), wordFor(statuses, node.at("status")));
    return html(R"(<div class="card pm-report"><div class="pm-heading"><h4>クリティカルパス</h4><span class="pm-strong pm-risk-{}">{}</span></div>
<div class="pm-fields"><div><strong>推定所要日数:</strong> {}日</div><div><strong>完了予測日:</strong> {}</div></div>{}</div>)",
        result.at("riskLevel").as_string(), wordFor(risks, result.at("riskLevel")), result.at("totalEstimatedDays").dump(),
        result.at("projectedCompletionDate").as_string(), nodes.empty() ? html(R"(<p class="pm-muted">依存関係のあるタスクがありません</p>)")
                                                                      : html(R"(<ol class="pm-path">{}</ol>)", nodes));
}

Html decomposition(const Json& tasks) {
    Html rows;
    for (const auto& task : tasks.items())
        rows += html(R"(<li><div class="pm-strong">{}{}</div><div class="pm-muted">{}</div><div>見積: {} · 依存タスク数: {}</div></li>)",
            task.at("title").as_string(), task.at("onCriticalPath").as_bool() ? html(R"( <span class="badge">クリティカルパス</span>)") : Html(),
            task.at("reason").as_string(), hours(task.at("estimatedHours")), task.at("dependencyCount").dump());
    return html(R"(<div class="card pm-report"><h4>タスク分解推奨</h4>{}</div>)", rows.empty()
        ? html(R"(<p class="pm-muted">分解推奨タスクはありません</p>)") : html(R"(<ul class="pm-splits">{}</ul>)", rows));
}

Html gompertz(const Json& report) {
    if (report.at("estimatedTotalBugs").as_number() <= 0)
        return html(R"(<div class="card pm-report"><h4>バグ収束予測 (ゴンペルツ曲線)</h4><p class="pm-muted">バグデータが不十分です。「bug」ラベル付きタスクが3件以上必要です。</p></div>)");
    Html date, rows;
    if (const auto& day = report.at("convergenceDate").as_string(); !day.empty()) date = html("<p><strong>95%収束予測日:</strong> {}</p>", day);
    for (const auto& point : report.at("dataPoints").items())
        rows += html("<tr><td>{}</td><td>{}</td><td>{}</td><td>{}</td></tr>", point.at("date").as_string(), point.at("cumulativeFound").dump(),
            point.at("cumulativeFixed").dump(), oneDecimal(point.at("predicted").as_number()));
    if (!rows.empty())
        rows = html(R"(<div class="pm-table"><table><thead><tr><th>日付</th><th>累積発見</th><th>累積修正</th><th>予測値</th></tr></thead><tbody>{}</tbody></table></div>)", rows);
    return html(R"(<div class="card pm-report"><h4>バグ収束予測 (ゴンペルツ曲線)</h4><div class="pm-figures">{}{}{}{}</div>{}{}</div>)",
        figure("発見済みバグ", report.at("totalBugsFound").dump()), figure("修正済みバグ", report.at("totalBugsFixed").dump()),
        figure("推定総バグ数", report.at("estimatedTotalBugs").dump()),
        figure("信頼度", std::to_string(percent(report.at("confidenceLevel"))) + "%"), date, rows);
}

portus::Reply index(Screen& screen) {
    const auto id = screen.call.param("id"), api = projectApi(id), here = projectAddress(id) + "/analytics";
    auto chosen = screen.field("tab");
    if (std::ranges::find(tabs, std::string_view(chosen), &Word::first) == tabs.end()) chosen = tabs.front().first;
    const auto address = withQuery(here, "tab", chosen == tabs.front().first ? "" : chosen);
    // Two of the reports answer an unknown project with empty figures.
    if (const auto project = screen.get(api); !project.error.empty()) return failed(screen, address, project);
    const auto answer = screen.get(api + "/analytics/" + (chosen == "critical" ? "critical-path" : chosen));
    // Bugs that cannot be forecast yet are no error.
    if (!answer.error.empty() && chosen != "gompertz") return failed(screen, address, answer);
    Html links;
    for (const auto& [value, label] : tabs) {
        const Link to(withQuery(here, "tab", value == tabs.front().first ? "" : value));
        links += chosen == value ? html(R"(<a class="button primary" aria-current="true" href="{}" data-swap="pm-message pm-tabs pm-report">{}</a>)", to, label)
                                 : html(R"(<a class="button" href="{}" data-swap="pm-message pm-tabs pm-report">{}</a>)", to, label);
    }
    const auto report = chosen == "progress" ? progress(answer.body) : chosen == "critical" ? criticalPath(answer.body)
        : chosen == "decomposition" ? decomposition(answer.body.at("recommendations")) : gompertz(answer.body);
    return screen.show({"分析ダッシュボード", "/pm", address, "pm.css",
        html(R"(<div class="pm-page"><div class="pm-heading"><div class="pm-title"><a class="button" role="button" href="/pm/{}">← タスク</a><h1>分析ダッシュボード</h1></div></div>
<div id="pm-message"></div>
<div id="pm-tabs" class="pm-filters" role="group" aria-label="分析の種類">{}</div><div id="pm-report">{}</div></div>)", id, links, report)});
}
}

void addAnalytics(Screens& screens) { screens.get("/pm/{id}/analytics", index); }
}
