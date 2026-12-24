// Domain: project-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// A date is only given when everyone with remaining work has an observed pace.
inline const auto pm_forecast = augur::post_only(
    [](const portus::Json& result, const auto&, const auto&, std::int64_t, const auto&) {
        const auto& assignees = result.at("assignees").items();
        const bool known = std::ranges::none_of(assignees, [](const portus::Json& entry) { return entry.at("daysToFinish").is_null(); });
        return result.at("projectedCompletionDate").is_string() == known;
    });
}
