// Domain: identity-access
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include "actio/access/task_view.hpp"
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// A restricted viewer without teams sees only the tasks they created or are assigned to.
inline const auto can_view_task = augur::post_only(
    [](bool visible, const access::TaskViewer& viewer, std::string_view owner,
       const std::optional<std::string>& assignee, const std::optional<std::string>& team) {
        if (viewer.unrestricted || owner == viewer.userId || assignee == viewer.userId) return visible;
        return !visible || (team.has_value() && !viewer.teamIds.empty());
    });
}
