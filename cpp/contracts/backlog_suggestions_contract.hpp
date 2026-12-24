// Domain: sprint-human-gates
#pragma once
#include "augur/contract_runtime.hpp"
#include "../src/db/backlog_suggestions.hpp"

namespace actio::contracts {
inline const auto backlog_suggestions = augur::post_only(
    [](const std::vector<BacklogSuggestion>& result, const portus::Json& tasks) {
        if (result.size() > 20) return false;
        const auto& rows = tasks.items();
        for (const auto& suggestion : result) {
            const auto& left = rows.at(suggestion.left);
            const auto& right = rows.at(suggestion.right);
            if (suggestion.left >= suggestion.right || left.at("projectId") != right.at("projectId")
                || left.at("status") == "done" || left.at("status") == "cancelled"
                || right.at("status") == "done" || right.at("status") == "cancelled"
                || (!left.at("groupId").as_string().empty() && left.at("groupId") == right.at("groupId"))
                || suggestion.shared.size() < 2 || suggestion.shared.size() > 5) return false;
        }
        return true;
    });
}
