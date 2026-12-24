// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio { enum class PlanKind; }

namespace actio::contracts {
// Removal answers one of Node's two messages, both naming the associated events.
inline const auto external_plan_delete = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user,
       std::string_view plan, PlanKind) {
        const auto& message = result.at("message").as_string();
        return !user.empty() && !plan.empty() && result.members().size() == 1
            && (message == "Plan and associated events deleted" || message == "MyPlan and associated events deleted");
    });
}
