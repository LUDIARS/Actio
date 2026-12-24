// Domain: team-management
#pragma once
#include "augur/contract_runtime.hpp"
#include "../sync.hpp"

namespace actio::contracts {
// Every requested scope has its own result, in order.
inline const auto team_sync_scopes = augur::post_only(
    [](const std::vector<team::ScopeResult>& results, const Call&, const std::string&, const std::vector<team::Scope>& scopes) {
        if (results.size() != scopes.size()) return false;
        for (std::size_t index = 0; index < scopes.size(); ++index) {
            const auto& [scope, synced, failure] = results[index];
            const bool known = failure.empty() || failure == "unreachable" || failure == "malformed" || failure == "persistence";
            if (scope != scopes[index] || !known || (!failure.empty() && synced != 0)) return false;
        }
        return true;
    });
}
