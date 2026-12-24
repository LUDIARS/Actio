// Domain: project-management
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
portus::Json resolvePmConflict(portus::DbConnection& connection, portus::DbDeadline deadline,
                               std::string_view id, const portus::Json& input);
// Store a merge decided outside the database, as Node's apply(). Returns false when the conflict is no longer
// pending. `external` is the version the merge was based on; it becomes the base of the next pull.
bool applyPmConflict(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id,
                     std::string_view resolution, const portus::Json& merged, const portus::Json& external);
}
