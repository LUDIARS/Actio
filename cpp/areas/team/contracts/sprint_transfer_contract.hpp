// Domain: team-management
#pragma once
#include <set>
#include "augur/contract_runtime.hpp"
#include "../sprint_transfer.hpp"

namespace actio::contracts {
// The report names the requested teams and mode, each id once, and a receipt only for a committed non-empty move.
inline const auto sprint_transfer = augur::post_only(
    [](const portus::Json& report, const portus::DbConnection&, portus::DbDeadline, const team::SprintTransfer& input,
       std::string_view) {
        for (const auto* key : {"sprintIds", "taskIds", "groupIds"}) {
            std::set<std::string> seen;
            for (const auto& id : report.at(key).items()) if (!seen.insert(id.as_string()).second) return false;
        }
        const bool committed = input.apply && !report.at("sprintIds").items().empty();
        return report.at("fromTeamId") == portus::Json(input.fromTeamId) && report.at("toTeamId") == portus::Json(input.toTeamId)
            && report.at("dryRun") == portus::Json(!input.apply) && report.at("transferId").is_string() == committed;
    });
}
