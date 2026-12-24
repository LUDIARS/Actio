// Domain: team-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "../project_plan.hpp"

namespace actio::contracts {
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
