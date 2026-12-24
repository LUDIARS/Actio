// Domain: group-collaboration
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// Only a system administrator, the owner or a leader manages a group.
inline const auto can_manage_group = augur::post_only(
    [](bool allowed, std::string_view systemRole, const std::optional<std::string>& memberRole) {
        return allowed == (systemRole == "admin" || (memberRole && (*memberRole == "owner" || *memberRole == "leader")));
    });
}
