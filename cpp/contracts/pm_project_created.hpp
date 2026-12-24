// Domain: project-management
#pragma once
#include <algorithm>
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_project_created = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline,
       const portus::Json& input, std::string_view, std::string_view) {
        const auto& config = result.at("sourceConfig");
        return result.at("id").is_string() && result.at("name") == input.at("name")
            && result.at("source") == input.at("source")
            && !config.find("token") && config.at("hasToken").as_bool();
    });
}
