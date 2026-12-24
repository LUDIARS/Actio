// Domain: team-management
#pragma once
#include <algorithm>
#include <set>
#include "augur/contract_runtime.hpp"
#include "../project_plan.hpp"

namespace actio::contracts {
// A code still registered is never reassigned, and a retired one is reassigned once.
inline const auto cc_project_renames = augur::post_only(
    [](const std::vector<team::ProjectRename>& renames, const std::vector<team::CcProject>& projects) {
        std::set<std::string> taken;
        for (const auto& project : projects) taken.insert(project.code);
        return std::ranges::all_of(renames, [&](const auto& rename) { return taken.insert(rename.from).second; });
    });
}
