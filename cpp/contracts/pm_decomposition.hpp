// Domain: project-management
#pragma once
#include <algorithm>
#include <chrono>
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_decomposition = augur::post_only(
    [](const portus::Json& result, const std::vector<portus::DbRow>& rows,
       std::chrono::system_clock::time_point) {
        const auto& recommendations = result.at("recommendations");
        return recommendations.is_array()
            && std::ranges::all_of(recommendations.items(), [&](const auto& recommendation) {
                return recommendation.at("dependencyCount").is_number()
                    && recommendation.at("onCriticalPath").is_bool()
                    && std::ranges::any_of(rows, [&](const auto& row) {
                        return row.at(0) == recommendation.at("taskId").as_string() && row.at(2) != "closed";
                    });
            });
    });
}
