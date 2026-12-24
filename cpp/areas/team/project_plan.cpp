// Domain: team-management
#include "project_plan.hpp"
#include <algorithm>
#include <set>
#include "augur/contract_runtime.hpp" /* augur-inject:import:99fe3cee */
#include "contracts/cc_project_parse_contract.hpp" /* augur-inject:contract-predicate:aac47977 */
#include "contracts/cc_project_renames_contract.hpp" /* augur-inject:contract-predicate:0ae89dfa */
#include "contracts/cc_project_bindings_contract.hpp" /* augur-inject:contract-predicate:98a793ff */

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

std::optional<std::vector<CcProject>> parseCcProjects(const Json& payload) { return ::augur::invoke_observed(::augur::ContractSpec{"C-194", "14230dbd", "areas/team/project_plan.cpp:51"}, actio::contracts::cc_project_parse, [&]() -> std::optional<std::vector<CcProject>> { /* augur-inject:contract-wrap:14230dbd */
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
}, payload); /* augur-inject:contract-end:14230dbd */ }

std::vector<ProjectRename> planProjectRenames(const std::vector<CcProject>& projects) { return ::augur::invoke_observed(::augur::ContractSpec{"C-195", "feb92b9e", "areas/team/project_plan.cpp:65"}, actio::contracts::cc_project_renames, [&]() -> std::vector<ProjectRename> { /* augur-inject:contract-wrap:feb92b9e */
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
}, projects); /* augur-inject:contract-end:feb92b9e */ }

std::vector<ProjectBinding> planTeamBindings(const std::vector<CcProject>& projects, const ProjectTeams& previous) { return ::augur::invoke_observed(::augur::ContractSpec{"C-196", "f29f29aa", "areas/team/project_plan.cpp:78"}, actio::contracts::cc_project_bindings, [&]() -> std::vector<ProjectBinding> { /* augur-inject:contract-wrap:f29f29aa */
    std::vector<ProjectBinding> bindings;
    for (const auto& project : projects) {
        if (project.teamIds.size() != 1) continue;
        const auto stored = previous.find(project.code);
        if (stored == previous.end() || !sameTeams(stored->second, project.teamIds))
            bindings.push_back({project.code, project.teamIds.front()});
    }
    return bindings;
}, projects, previous); /* augur-inject:contract-end:f29f29aa */ }
}
