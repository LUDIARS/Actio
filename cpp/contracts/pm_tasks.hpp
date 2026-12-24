// Domain: project-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_tasks = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline,
       std::string_view project) {
        const auto& tasks = result.at("tasks");
        return tasks.is_array() && std::ranges::all_of(tasks.items(), [&](const auto& task) {
            return task.at("projectId").as_string() == project && task.at("id").is_string();
        });
    });
}
