// Domain: project-management
#include "pm_decomposition_read.hpp"
#include <algorithm>
#include <format>
#include <functional>
#include <map>
#include <set>
#include "augur/contract_runtime.hpp" /* augur-inject:import:99070655 */
#include "../../contracts/pm_decomposition.hpp" /* augur-inject:contract-predicate:94bef7fb */

namespace actio {
namespace {
using portus::Json;

Json estimatedHours(const portus::DbRow& row) {
    return row.at(3) ? Json::parse(*row.at(3)) : Json{};
}

struct DecompositionInputs {
    double averageHours = 8;
    std::map<std::string, std::size_t, std::less<>> dependents;

    explicit DecompositionInputs(const std::vector<portus::DbRow>& rows) {
        double sum = 0;
        std::size_t count = 0;
        for (const auto& row : rows) {
            const auto hours = estimatedHours(row).as_number();
            if (hours > 0) {
                sum += hours;
                ++count;
            }
            const auto blockedBy = Json::parse(row.at(5).value());
            std::set<std::string_view> unique;
            for (const auto& predecessor : blockedBy.items()) unique.insert(predecessor.as_string());
            for (const auto predecessor : unique) ++dependents[std::string(predecessor)];
        }
        if (count > 0) averageHours = sum / static_cast<double>(count);
    }
};

void appendReason(std::string& reason, std::string_view extra) {
    if (!reason.empty()) reason += "; ";
    reason += extra;
}
}

Json calculatePmDecomposition(const std::vector<portus::DbRow>& rows,
                              std::chrono::system_clock::time_point now) { return ::augur::invoke_observed(::augur::ContractSpec{"C-70", "ff83cb55", "src/db/pm_decomposition.cpp:45"}, actio::contracts::pm_decomposition, [&]() -> Json { /* augur-inject:contract-wrap:ff83cb55 */
    const DecompositionInputs inputs(rows);
    const auto path = calculatePmCriticalPath(rows, now);
    std::set<std::string_view> criticalIds;
    for (const auto& node : path.at("path").items()) criticalIds.insert(node.at("taskId").as_string());
    Json::Array recommendations;
    for (const auto& row : rows) {
        if (row.at(2) == "closed") continue;
        const auto& id = row.at(0).value();
        const auto estimate = estimatedHours(row);
        const auto hours = estimate.as_number();
        const bool critical = criticalIds.contains(id);
        const auto dependent = inputs.dependents.find(id);
        const auto count = dependent == inputs.dependents.end() ? 0 : dependent->second;
        std::string reason;
        if (hours > inputs.averageHours * 2)
            appendReason(reason, std::format("見積もり({}h)がチーム平均({:.1f}h)の2倍以上", hours, inputs.averageHours));
        if (critical && Json::parse(row.at(4).value()).items().size() <= 1)
            appendReason(reason, "クリティカルパス上の単一担当タスク — 並列化を検討");
        if (count >= 3) appendReason(reason, std::format("{}個のタスクがこのタスクに依存 — ボトルネック", count));
        if (!reason.empty()) recommendations.push_back(Json::object({
            {"taskId", id}, {"title", row.at(1).value()}, {"reason", std::move(reason)},
            {"estimatedHours", estimate}, {"dependencyCount", count}, {"onCriticalPath", critical}
        }));
    }
    std::stable_sort(recommendations.begin(), recommendations.end(), [](const Json& left, const Json& right) {
        const auto leftCritical = left.at("onCriticalPath").as_bool();
        const auto rightCritical = right.at("onCriticalPath").as_bool();
        if (leftCritical != rightCritical) return leftCritical;
        return left.at("dependencyCount").as_number() > right.at("dependencyCount").as_number();
    });
    return Json::object({{"recommendations", Json(std::move(recommendations))}});
}, rows, now); /* augur-inject:contract-end:ff83cb55 */ }

Json readPmDecomposition(portus::DbConnection& connection, portus::DbDeadline deadline,
                         std::string_view project) {
    return calculatePmDecomposition(loadPmAnalysisTasks(connection, deadline, project),
                                    std::chrono::system_clock::now());
}
}
