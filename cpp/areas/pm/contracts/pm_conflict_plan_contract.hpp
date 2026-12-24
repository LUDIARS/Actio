// Domain: project-management
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// A plan either merges all nine fields or names the fields a model or a person has to merge.
inline const auto pm_conflict_plan = augur::post_only(
    [](const auto& plan, const portus::Json& base, const portus::Json&, const portus::Json&) {
        return plan.overlapping.empty() ? plan.merged.members().size() == base.members().size() : plan.merged.is_null();
    });
}
