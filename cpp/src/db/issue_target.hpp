// Domain: task-modules
#pragma once
#include "actio/access/task_view.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
struct IssueTarget {
    std::string_view type;
    std::string_view id;
    bool operator==(const IssueTarget&) const = default;
};

IssueTarget parseIssueTarget(std::string_view type, std::string_view id);
// The extension data of a task belongs to those who see the task: 404 for an unknown task, 403 for a hidden one.
void requireIssueTarget(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const IssueTarget&);

inline bool issueRowsMatchTarget(const portus::Json& list, const IssueTarget& target) {
    if (!list.is_array()) return false;
    for (const auto& row : list.items())
        if (row.at("targetType") != portus::Json(target.type) || row.at("targetId") != portus::Json(target.id))
            return false;
    return true;
}
}
