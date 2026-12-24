// Domain: project-management
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_gompertz = augur::post_only(
    [](const portus::Json& report, std::string_view project, const auto& series, std::int64_t) {
        const auto confidence = report.at("confidenceLevel").as_number(-1);
        return report.at("projectId").as_string() == project && report.at("dataPoints").items().size() == series.size()
            && confidence >= 0 && confidence <= 1
            && (series.size() < 3 || report.at("estimatedTotalBugs").as_number() >= report.at("totalBugsFound").as_number());
    });
}
