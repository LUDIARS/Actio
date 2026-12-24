// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// An open task is taken with the Actio reference, one in progress only receives the reference, a closed one nothing.
inline const auto plan_revision_writeback = augur::post_only(
    [](const std::optional<portus::Json>& result, const portus::Json& task, const std::string& actioTask) {
        const auto& status = task.at("status").as_string();
        const portus::Json reference = "actio:" + actioTask;
        if (status != "open" && (status != "in_progress" || task.at("externalRef") == reference)) return !result;
        return result && result->at("externalRef") == reference && result->at("expectedRevision") == task.at("revision")
            && !result->find("assignee") && (status == "open" ? result->at("status") == portus::Json("in_progress") : !result->find("status"));
    });
}
