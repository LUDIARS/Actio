// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// A created plan is active, belongs to the user and repeats on the submitted weekdays.
inline const auto external_plan_create = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user,
       const portus::Json& input) {
        const auto start = result.at("startPeriod").as_number(-1);
        return result.at("userId").as_string() == user && result.at("name") == input.at("name")
            && result.at("days") == input.at("days") && start >= 0 && start <= 10
            && result.at("isActive") == portus::Json(true) && result.at("duration").as_number() >= 1;
    });
}
