#include "admins.hpp"
#include <algorithm>
#include "planning_unicode.hpp"
#include "portus/util.hpp"

namespace actio::sprint {
std::map<std::string, std::string> parseCcAdmins(std::string_view setting) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto word = [&](char c) { return digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-'; };
    std::map<std::string, std::string> admins;
    const auto value = trimPlanningInput(setting);
    if (value.empty()) return admins;
    for (const auto& entry : portus::split(value, ',')) {
        auto parts = portus::split(entry, ':');
        if (parts.size() != 2) return {};
        const auto alias = trimPlanningInput(parts[0]);
        const auto id = trimPlanningInput(parts[1]);
        if (alias.empty() || alias.size() > 32 || !std::ranges::all_of(alias, word)
            || id.size() < 17 || id.size() > 20 || !std::ranges::all_of(id, digit) || !admins.emplace(id, alias).second)
            return {};
    }
    return admins;
}
}
