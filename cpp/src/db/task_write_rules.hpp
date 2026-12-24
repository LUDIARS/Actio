// Domain: task-modules
#pragma once
#include "actio/caller.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Validate the effective task state against current team, provenance and planning rules. input is the request as
// submitted, which tells an executor the caller named from one that was filled in.
void validateTaskWrite(portus::DbConnection& connection, portus::DbDeadline deadline,
                       const Caller& caller, portus::Json& changes, const portus::Json& current, const portus::Json& input);
// Make an AI assignee the executor of a team task, and give the work back to a person when the AI member is
// unassigned. Throws WriteError when the request names another executor.
void alignTaskExecutor(portus::Json& changes, const portus::Json& current, const portus::Json& input);
// Apply the lane endpoint's membership, sprint, deadline and duration rules.
portus::Json validateTaskLaneChange(portus::DbConnection& connection, portus::DbDeadline deadline,
                                   const Caller& caller, const portus::Json& input, const portus::Json& current);
// A member of the team. The local owner is eligible only for their own request, once the team is known to exist.
bool validTaskAssignee(portus::DbConnection& connection, portus::DbDeadline deadline,
                       const Caller& caller, std::string_view team, std::string_view assignee);
}
