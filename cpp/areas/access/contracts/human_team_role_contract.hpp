// Domain: identity-access
#pragma once
#include <string>
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// An AI member or a service never holds a role that allows human decisions; a person keeps the stored role.
inline const auto human_team_role = augur::post_only(
    [](const std::string& result, std::string_view user, std::string_view role) {
        return user.starts_with("ai:") || user.starts_with("service:") || role == "ai" ? result.empty() : result == role;
    });
}
