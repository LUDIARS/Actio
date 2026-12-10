#include "issue_target.hpp"
#include "write_input.hpp"

namespace actio {
IssueTarget parseIssueTarget(std::string_view type, std::string_view id) {
    if (type != "event" && type != "task") throw WriteError("invalid type");
    if (id.empty() || id.contains('\0')) throw WriteError("target not found", 404);
    return {type, id};
}

bool issueTargetExists(portus::DbConnection& connection, portus::DbDeadline deadline, const IssueTarget& target) {
    // Node treats event references as opaque and the local owner can view every existing task.
    return target.type != "task"
        || !connection.query({"SELECT 1 FROM tasks WHERE id = $1", {target.id}, 1}, deadline).empty();
}

void requireIssueTarget(portus::DbConnection& connection, portus::DbDeadline deadline, const IssueTarget& target) {
    if (!issueTargetExists(connection, deadline, target)) throw WriteError("target not found", 404);
}
}
