// Domain: project-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_conflicts = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline,
       std::string_view project) {
        const auto& conflicts = result.at("conflicts");
        return conflicts.is_array() && std::ranges::all_of(conflicts.items(), [&](const auto& conflict) {
            return conflict.at("projectId").as_string() == project
                && conflict.at("status").as_string() == "pending";
        });
    });
}
