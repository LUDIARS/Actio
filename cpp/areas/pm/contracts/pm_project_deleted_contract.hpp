// Domain: project-management
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_project_deleted = augur::post_only(
    [](const portus::Json& result, const auto& operations, const auto&, const auto& project, std::string_view) {
        return result.at("deleted").as_string() == project.id && !operations.running(project.id);
    });
}
