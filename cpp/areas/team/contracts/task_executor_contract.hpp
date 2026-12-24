// Domain: task-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// A team task assigned to `ai:<call_name>` leaves with that AI member as its executor. Conflicts are rejected.
inline const auto task_executor = augur::post_only(
    [](const portus::Json& changes, const portus::Json& current, const portus::Json&) {
        const auto effective = [&](std::string_view key) {
            const auto* value = changes.find(key);
            return value ? *value : current.at(key);
        };
        const auto assignee = effective("assigneeId").as_string();
        if (effective("teamId").as_string().empty() || !assignee.starts_with("ai:") || assignee.size() == 3) return true;
        return effective("executorType") == "ai" && effective("aiExecutor") == portus::Json(assignee.substr(3));
    });
}
