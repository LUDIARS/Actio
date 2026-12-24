// Domain: project-management
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_task_validation = augur::post_only(
    [](const portus::Json& result, const portus::Json& task, std::string_view validatedAt) {
        const auto& issues = result.at("issues");
        const auto& suggestions = result.at("suggestions");
        const auto& score = result.at("score");
        return result.at("taskId") == task.at("id")
            && result.at("validatedAt").as_string() == validatedAt
            && issues.is_array() && suggestions.is_array() && issues.items().size() == suggestions.items().size()
            && score.is_number() && score.as_number() >= 0 && score.as_number() <= 100;
    });
}
