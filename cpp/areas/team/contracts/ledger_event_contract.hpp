// Domain: team-management
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// An event exists only for a changed status, and names the task, its project and the new status.
inline const auto ledger_event = augur::post_only(
    [](const portus::Json& result, const portus::Json& before, const portus::Json& after, std::string_view origin) {
        if (result.is_null()) return true;
        const auto& id = after.at("id").as_string();
        return before.at("status") != after.at("status") && result.at("project_code") == after.at("projectId")
            && result.at("target_key") == portus::Json("actio-task:" + id) && result.at("origin") == portus::Json(origin)
            && result.at("event_key").as_string().starts_with("at:task-status:" + id + ':' + after.at("status").as_string() + ':');
    });
}
