#pragma once
#include <algorithm>
#include <set>
#include "augur/contract_runtime.hpp"
#include "project_plan.hpp"

namespace actio::contracts {
// Every entry is kept, and a project never claims its own code.
inline const auto cc_project_parse = augur::post_only(
    [](const std::optional<std::vector<team::CcProject>>& projects, const portus::Json& payload) {
        if (!projects) return true;
        const auto& entries = payload.at("entries").items();
        if (projects->size() != entries.size()) return false;
        for (std::size_t index = 0; index < entries.size(); ++index) {
            const auto& project = (*projects)[index];
            if (portus::Json(project.code) != entries[index].at("code")
                || std::ranges::find(project.renamedFrom, project.code) != project.renamedFrom.end()) return false;
        }
        return true;
    });

// A code still registered is never reassigned, and a retired one is reassigned once.
inline const auto cc_project_renames = augur::post_only(
    [](const std::vector<team::ProjectRename>& renames, const std::vector<team::CcProject>& projects) {
        std::set<std::string> taken;
        for (const auto& project : projects) taken.insert(project.code);
        return std::ranges::all_of(renames, [&](const auto& rename) { return taken.insert(rename.from).second; });
    });

// Only a project with exactly one team, different from before, may give its team to tasks.
inline const auto cc_project_bindings = augur::post_only(
    [](const std::vector<team::ProjectBinding>& bindings, const std::vector<team::CcProject>& projects,
       const team::ProjectTeams& previous) {
        return std::ranges::all_of(bindings, [&](const auto& binding) {
            const std::vector<std::string> only{binding.teamId};
            const auto stored = previous.find(binding.code);
            return std::ranges::any_of(projects, [&](const auto& project) { return project.code == binding.code && project.teamIds == only; })
                && (stored == previous.end() || stored->second != only);
        });
    });
}
