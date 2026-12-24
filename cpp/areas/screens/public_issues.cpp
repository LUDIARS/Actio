// Domain: web-frontend
// /public/issues: the issues of public projects, for anyone (spec/feature/public-issues.md). It shows the fields of
// GET /api/public/issues that are named here and no others.
#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include "dispatch.hpp"
#include "plain.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"
#include "public_issue_view.hpp"

namespace actio::screens {
namespace {
using portus::Json;
using Choice = std::pair<std::string_view, std::string_view>;

constexpr std::array<Choice, 5> statuses{{{"open", "未着手"}, {"in_progress", "対応中"}, {"blocked", "保留"}, {"done", "完了"}, {"cancelled", "取り下げ"}}};
constexpr std::array<Choice, 4> priorities{{{"low", "低"}, {"medium", "中"}, {"high", "高"}, {"critical", "緊急"}}};
constexpr std::array<Choice, 4> severities{{{"s1", "致命"}, {"s2", "重大"}, {"s3", "通常"}, {"s4", "軽微"}}};

template<std::size_t Size> std::string_view labelOf(const std::array<Choice, Size>& choices, const Json& value) {
    const std::string_view text = value.as_string();
    const auto found = std::ranges::find(choices, text, &Choice::first);
    return text.empty() ? "—" : found == choices.end() ? text : found->second;
}

// "2026/12/3" in Japan time.
std::string day(const Json& value) {
    const auto at = portus::parse_iso8601_ms(value.as_string());
    if (!at) return "—";
    const std::chrono::sys_time<std::chrono::milliseconds> japan{std::chrono::milliseconds(*at) + std::chrono::hours(9)};
    const std::chrono::year_month_day date{std::chrono::floor<std::chrono::days>(japan)};
    return std::format("{}/{}/{}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()));
}

Html titleCell(const Json& issue) {
    const auto& summary = issue.at("summary").as_string();
    return html(R"(<td><strong>{}</strong>{}</td>)", issue.at("title").as_string(),
        summary.empty() ? Html() : html(R"(<div class="note">{}</div>)", summary));
}

Html none() { return html(R"(<p class="note">ありません</p>)"); }

Html bounties(const Json& bounty) {
    if (!bounty.at("available").as_bool()) return html(R"(<p class="note">取得できません</p>)");
    Html rows;
    for (const auto& issue : bounty.at("issues").items()) {
        const auto& name = issue.at("publicName").as_string();
        const auto& reward = issue.at("rewardTokens");
        rows += html(R"(<tr>{}<td>{}</td><td>{}</td><td>{}</td><td>{}</td><td>{}</td><td>{}</td></tr>)", titleCell(issue),
            labelOf(severities, issue.at("severity")),
            labelOf(statuses, issue.at("taskStatus").is_null() ? issue.at("status") : issue.at("taskStatus")),
            name.empty() ? "—" : name, reward.is_number() ? reward.dump() : "—", day(issue.at("receivedAt")), day(issue.at("deployedAt")));
    }
    if (rows.empty()) return none();
    return html(R"(<div class="public-scroll"><table><thead><tr><th>題名</th><th>深刻度</th><th>状態</th><th>報告者</th><th>報奨</th><th>受付</th><th>反映</th></tr></thead><tbody>{}</tbody></table></div>)", rows);
}

Html issues(const Json& all) {
    Html rows;
    for (const auto& issue : all.items())
        rows += html(R"(<tr>{}<td>{}</td><td>{}</td><td>{}</td><td>{}</td></tr>)", titleCell(issue), labelOf(statuses, issue.at("status")),
            labelOf(priorities, issue.at("priority")), day(issue.at("createdAt")), day(issue.at("completedAt")));
    if (rows.empty()) return none();
    return html(R"(<div class="public-scroll"><table><thead><tr><th>題名</th><th>状態</th><th>優先度</th><th>作成</th><th>完了</th></tr></thead><tbody>{}</tbody></table></div>)", rows);
}
}

void addPublicIssueScreen(Area& area) {
    area.route("GET", "/public/issues", Guard::open(), [dispatch = Dispatch::attach(area)](HttpCall& call) {
        // An unreadable project shows every public one, as before.
        const auto project = call.request.query_first("project").value_or("");
        const auto reply = dispatch->call(call.request, "GET",
            isPublicIssueProject(project) ? "/api/public/issues?project=" + project : "/api/public/issues");
        const auto answer = reply.status == 200 ? Json::parse(reply.body) : Json();
        Html sections;
        if (answer.is_null()) sections = html(R"(<p class="note">取得できません</p>)");
        for (const auto& one : answer.at("projects").items())
            sections += html(R"(<section><h2>{}</h2><h3>バウンティのイシュー</h3>{}<h3>イシュー</h3>{}</section>)", one.at("project").as_string(),
                bounties(one.at("bounty")), issues(one.at("issues")));
        return showPlain(call, {"パブリックイシュー", "public_issues.css",
            html(R"(<main class="public-page"><h1>パブリックイシュー</h1>{}</main>)", sections), reply.status});
    }, {.timeout = std::chrono::seconds(10), .maxBodyBytes = {}});
}
}
