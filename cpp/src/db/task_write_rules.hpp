#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Validate the effective task state against current team, provenance and planning rules. input is the request as
// submitted, which tells an executor the caller named from one that was filled in.
void validateTaskWrite(portus::DbConnection& connection, portus::DbDeadline deadline,
                       portus::Json& changes, const portus::Json& current, const portus::Json& input);
// Make an AI assignee the executor of a team task, and give the work back to a person when the AI member is
// unassigned. Throws WriteError when the request names another executor.
void alignTaskExecutor(portus::Json& changes, const portus::Json& current, const portus::Json& input);
// Apply the lane endpoint's membership, sprint, deadline and duration rules.
portus::Json validateTaskLaneChange(portus::DbConnection& connection, portus::DbDeadline deadline,
                                   const portus::Json& input, const portus::Json& current);
// The local owner is eligible once the caller verifies that the team exists.
bool validTaskAssignee(portus::DbConnection& connection, portus::DbDeadline deadline,
                       std::string_view team, std::string_view assignee);
}
