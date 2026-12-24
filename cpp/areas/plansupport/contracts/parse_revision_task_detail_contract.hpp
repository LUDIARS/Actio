// Domain: external-modules
#pragma once
#include <string>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// A parsed revision task belongs to the requested project and task.
inline const auto parse_revision_task_detail = augur::post_only(
    [](const portus::Json& result, const portus::Json&, const std::string& project, const std::string& task) {
        return result.at("task").at("projectId") == portus::Json(project) && result.at("task").at("id") == portus::Json(task)
            && result.at("payload").at("annotations").is_array();
    });
}
