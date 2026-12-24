// Domain: external-modules
#pragma once
#include <functional>
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "../external_tasks.hpp"

namespace actio::contracts {
// Only a task with a project changes, and exactly a finished one has a completion time after a status change.
inline const auto update_project_task = augur::post_only(
    [](const actio::collab::ProjectTaskChange& change, const actio::collab::Session&, std::string_view id,
       const std::function<const portus::Json&()>&) {
        const auto& after = change.after;
        const bool moved = change.before.at("status") != after.at("status");
        return after.at("id") == portus::Json(id) && !after.at("projectId").as_string().empty()
            && (!moved || (after.at("status") == portus::Json("done")) == !after.at("completedAt").is_null());
    });
}
