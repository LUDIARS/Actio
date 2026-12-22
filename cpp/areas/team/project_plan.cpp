#include "project_plan.hpp"
#include <algorithm>
#include <set>

namespace actio::team {
namespace {
using portus::Json;

// ^[A-Za-z0-9._-]{1,64}$
bool projectCode(std::string_view code) {
    return !code.empty() && code.size() <= 64 && std::ranges::all_of(code, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '_' || c == '-';
    });
}

void addOnce(std::vector<std::string>& values, const std::string& value) {
    if (std::ranges::find(values, value) == values.end()) values.push_back(value);
}

// A malformed renamed_from only gives up following the rename.
std::vector<std::string> parseRenamedFrom(const Json& value, const std::string& code) {
    std::vector<std::string> codes;
    const auto add = [&](const Json& old) {
        if (old.is_string() && projectCode(old.as_string()) && old.as_string() != code) addOnce(codes, old.as_string());
    };
    add(value);
    for (const auto& old : value.items()) add(old);
    return codes;
}

std::optional<std::vector<std::string>> parseTeamIds(const Json& entry) {
    std::vector<std::string> ids;
    const auto* teams = entry.find("teams");
    if (!teams) return ids;
    if (!teams->is_array()) return std::nullopt;
    for (const auto& team : teams->items()) {
        const auto& id = team.at("id").as_string();
        if (id.empty()) return std::nullopt;
        addOnce(ids, id);
    }
    return ids;
}

bool sameTeams(const std::vector<std::string>& a, const std::vector<std::string>& b) {
    return a.size() == b.size()
        && std::ranges::all_of(b, [&](const std::string& id) { return std::ranges::find(a, id) != a.end(); });
}
}

std::optional<std::vector<CcProject>> parseCcProjects(const Json& payload) {
    const auto* entries = payload.find("entries");
    if (!entries || !entries->is_array()) return std::nullopt;
    std::vector<CcProject> projects;
    for (const auto& entry : entries->items()) {
        const auto& code = entry.at("code").as_string();
        const auto& name = entry.at("project").as_string();
        auto teamIds = parseTeamIds(entry);
        if (!projectCode(code) || name.empty() || !teamIds) return std::nullopt;
        projects.push_back({code, name, std::move(*teamIds), parseRenamedFrom(entry.at("renamed_from"), code)});
    }
    return projects;
}

std::vector<ProjectRename> planProjectRenames(const std::vector<CcProject>& projects) {
    // Codes compare case-sensitively, so `LD` and `Ld` stay apart.
    std::set<std::string> settled;
    for (const auto& project : projects) settled.insert(project.code);
    std::vector<ProjectRename> renames;
    for (const auto& project : projects) {
        for (const auto& from : project.renamedFrom) {
            if (settled.insert(from).second) renames.push_back({from, project.code});
        }
    }
    return renames;
}

std::vector<ProjectBinding> planTeamBindings(const std::vector<CcProject>& projects, const ProjectTeams& previous) {
    std::vector<ProjectBinding> bindings;
    for (const auto& project : projects) {
        if (project.teamIds.size() != 1) continue;
        const auto stored = previous.find(project.code);
        if (stored == previous.end() || !sameTeams(stored->second, project.teamIds))
            bindings.push_back({project.code, project.teamIds.front()});
    }
    return bindings;
}
}
