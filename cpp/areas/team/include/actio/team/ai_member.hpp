// Domain: team-management
#pragma once
// AI members sit in team_members as `ai:<call_name>` with the role "ai". They may be an assignee, but never act.
#include <algorithm>
#include <optional>
#include <string_view>

namespace actio::team {
inline constexpr std::string_view ai_member_prefix = "ai:";
inline constexpr std::string_view ai_member_role = "ai";
inline constexpr const char* ai_member_route_error = "AI members are managed through /api/teams/:teamId/ai-members";

inline bool isAiMember(std::string_view id) { return id.starts_with(ai_member_prefix); }

// The call_name of an AI member, or nothing for a person.
inline std::optional<std::string_view> aiCallName(std::string_view id) {
    if (!isAiMember(id) || id.size() == ai_member_prefix.size()) return std::nullopt;
    return id.substr(ai_member_prefix.size());
}

// ^[A-Za-z0-9._/@-]{1,120}$
inline bool isAiCallName(std::string_view value) {
    return !value.empty() && value.size() <= 120 && std::ranges::all_of(value, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
            || c == '.' || c == '_' || c == '/' || c == '@' || c == '-';
    });
}
}
