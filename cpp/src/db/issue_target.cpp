// Domain: task-modules
#include "issue_target.hpp"
#include "write_input.hpp"

namespace actio {
IssueTarget parseIssueTarget(std::string_view type, std::string_view id) {
    if (type != "event" && type != "task") throw WriteError("invalid type");
    if (id.empty() || id.contains('\0')) throw WriteError("target not found", 404);
    return {std::string(type), std::string(id)};
}

void requireIssueTarget(portus::DbConnection& connection, portus::DbDeadline deadline, const access::TaskViewer& viewer,
                        const IssueTarget& target) {
    // Node treats event references as opaque.
    if (target.type != "task") return;
    const auto rows = connection.query({"SELECT owner_id, assignee_id, team_id FROM tasks WHERE id = $1", {target.id}, 1}, deadline);
    if (rows.empty()) throw WriteError("target not found", 404);
    const auto& task = rows.front();
    if (!access::canViewTask(viewer, task.at(0).value(), task.at(1), task.at(2))) throw WriteError("Forbidden", 403);
}
}
