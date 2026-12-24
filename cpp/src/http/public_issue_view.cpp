// Domain: external-modules
#include "public_issue_view.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <set>
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:4eebb5e6 */
#include "../../contracts/public_issue_projects.hpp" /* augur-inject:contract-predicate:d29aaf34 */
#include "../../contracts/public_issue_bounties.hpp" /* augur-inject:contract-predicate:9e9dd0be */

namespace actio {
namespace {
using portus::Json;

Json publicText(const Json& value) {
    if (!value.is_string()) return {};
    auto text = portus::trim(value.as_string());
    if (text.empty()) return {};
    constexpr std::size_t limit = 2000;
    std::size_t units = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto byte = static_cast<unsigned char>(text[i]);
        if ((byte & 0xc0) == 0x80) continue;
        units += byte >= 0xf0 ? 2 : 1;
        if (units > limit) return Json(text.substr(0, i));
    }
    return Json(text);
}

Json timestamp(const Json& value) {
    using namespace std::chrono;
    const auto n = value.as_number();
    if (!value.is_number() || !(n >= 0 && n <= 253402300799999.0)) return {};
    const auto time = sys_time<milliseconds>(milliseconds(static_cast<long long>(n)));
    const auto date = floor<days>(time);
    return Json(std::format("{:%F}T{:%T}Z", date, hh_mm_ss{time - date}));
}

Json parseReport(const Json& report) {
    const auto id = publicText(report.at("report_id").is_null() ? report.at("id") : report.at("report_id"));
    const auto title = publicText(report.at("title").is_null() ? report.at("public_title") : report.at("title"));
    if (id.is_null() || title.is_null()) return {};
    auto severity = publicText(report.at("severity"));
    const auto& s = severity.as_string();
    if (s != "s1" && s != "s2" && s != "s3" && s != "s4") severity = Json();
    const auto& reward = report.at("reward_tokens");
    return Json::object({
        {"reportId", id}, {"title", title}, {"summary", publicText(report.find("summary")
            ? report.at("summary") : report.at("public_summary"))},
        {"severity", severity}, {"status", publicText(report.at("status"))},
        {"publicName", publicText(report.find("reporter") ? report.at("reporter") : report.at("public_name"))},
        {"rewardTokens", reward.is_number() && std::isfinite(reward.as_number()) && reward.as_number() >= 0
            ? reward : Json()},
        {"receivedAt", timestamp(report.at("received_at"))}, {"deployedAt", timestamp(report.at("deployed_at"))}
    });
}
}

bool isPublicIssueProject(std::string_view code) {
    return !code.empty() && code.size() <= 64 && std::ranges::all_of(code, [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
            || c == '_' || c == '-' || c == '.';
    });
}

Json selectPublicProjects(const Json& payload, std::string_view project) { return ::augur::invoke_observed(::augur::ContractSpec{"C-83", "00e56ee0", "src/http/public_issue_view.cpp:65"}, actio::contracts::public_issue_projects, [&]() -> Json { /* augur-inject:contract-wrap:00e56ee0 */
    auto selected = Json::array();
    std::set<std::string_view> seen;
    const auto& codes = payload.at("projects").is_array() ? payload.at("projects") : payload.at("codes");
    for (const auto& item : codes.items()) {
        const auto& code = item.is_object() ? item.at("code").as_string() : item.as_string();
        if (isPublicIssueProject(code) && (project.empty() || project == code) && seen.insert(code).second)
            selected.push_back(code);
    }
    return selected;
}, payload, project); /* augur-inject:contract-end:00e56ee0 */ }

Json publicBountyRows(const Json& payload, std::string_view project) { return ::augur::invoke_observed(::augur::ContractSpec{"C-84", "305fcf56", "src/http/public_issue_view.cpp:77"}, actio::contracts::public_issue_bounties, [&]() -> Json { /* augur-inject:contract-wrap:305fcf56 */
    if ((payload.find("project") && payload.at("project").as_string() != project)
        || !payload.at("reports").is_array()) return {};
    auto rows = Json::array();
    for (const auto& report : payload.at("reports").items()) {
        if (report.find("project") && report.at("project").as_string() != project) continue;
        auto row = parseReport(report);
        if (!row.is_null()) rows.push_back(std::move(row));
    }
    return rows;
}, payload, project); /* augur-inject:contract-end:305fcf56 */ }
}
