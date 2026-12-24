// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// The priority follows the pattern type exactly as Node assigns it.
inline const auto external_myplan_create = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user,
       const portus::Json& input) {
        const bool special = result.at("patternType") == portus::Json("special");
        return result.at("userId").as_string() == user && result.at("name") == input.at("name")
            && result.at("priority").as_number(-1) == (special ? 10 : 0)
            && result.at("isActive") == portus::Json(true) && result.at("weeklySchedule").is_object();
    });
}
