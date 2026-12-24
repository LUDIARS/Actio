// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// Special patterns come first, and priority does not rise within the same group.
inline const auto external_myplan_list = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user) {
        const auto& plans = result.at("plans").items();
        for (std::size_t i = 0; i < plans.size(); ++i) {
            if (plans[i].at("userId").as_string() != user) return false;
            if (i == 0) continue;
            const bool before = plans[i - 1].at("patternType") == portus::Json("special");
            const bool current = plans[i].at("patternType") == portus::Json("special");
            if (current && !before) return false;
            if (current == before && plans[i].at("priority").as_number() > plans[i - 1].at("priority").as_number())
                return false;
        }
        return true;
    });
}
