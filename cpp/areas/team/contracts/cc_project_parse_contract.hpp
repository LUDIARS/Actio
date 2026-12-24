// Domain: team-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "../project_plan.hpp"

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
}
