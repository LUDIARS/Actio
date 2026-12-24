// Domain: team-management
#pragma once
#include <optional>
#include <string>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::team {
struct SprintTransfer {
    std::string fromTeamId;
    std::string toTeamId;
    bool apply = false;
    // Move back exactly what this recorded transfer moved.
    std::optional<std::string> reverseTransferId;
};

// The request body, or issues for the 400 answer.
struct TransferInput {
    std::optional<SprintTransfer> transfer;
    portus::Json issues;
};
TransferInput parseSprintTransfer(const portus::Json& body);

// Move a team's sprints with their tasks, groups and gate records to another team in one transaction under both
// planning locks, and leave a receipt. Without `apply` it only reports the ids. Throws HttpReject like Node's
// PlanningError.
portus::Json transferTeamSprints(portus::DbConnection& connection, portus::DbDeadline deadline,
                                 const SprintTransfer& input, std::string_view actor);
}
