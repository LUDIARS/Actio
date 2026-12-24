// Domain: project-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_project_updated = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline,
       std::string_view id, const portus::Json& input, std::string_view) {
        const auto& config = result.at("sourceConfig");
        return result.at("id").as_string() == id && !config.find("token")
            && config.at("hasToken").is_bool()
            && (!input.find("sourceConfig") || config.at("hasToken").as_bool())
            && (!input.find("name") || result.at("name") == input.at("name"))
            && (!input.find("syncIntervalMinutes")
                || result.at("syncIntervalMinutes") == input.at("syncIntervalMinutes"));
    });
}
