// Domain: identity-access
#pragma once
#include <string>
#include <string_view>

namespace actio::access {
// AI members sit in team_members as `ai:<call name>`.
inline bool isAiMember(std::string_view user) { return user.starts_with("ai:"); }

// The stored team role as far as it allows human decisions; empty for an AI member or a service whatever its row says.
std::string humanTeamRole(std::string_view user, std::string_view role);
}
