// Domain: identity-access
#pragma once
// Which tasks a caller may see (spec/feature/task-visibility.md). Reject anonymous callers before asking.
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "actio/area.hpp"

namespace actio::access {
struct TaskViewer {
    bool unrestricted = false;
    std::string userId;
    // Empty when unrestricted. Read for every request, so a removed member loses access at once.
    std::vector<std::string> teamIds;
};

// Administrators and the local owner see every task; anyone else needs a tie to the task.
TaskViewer resolveTaskViewer(Call& call);

// The caller created the task, is assigned to it, or belongs to its team.
bool canViewTask(const TaskViewer& viewer, std::string_view owner, const std::optional<std::string>& assignee,
                 const std::optional<std::string>& team);
}
