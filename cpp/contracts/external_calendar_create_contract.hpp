// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// A created event belongs to the key's user and keeps the submitted slot inside Node's ranges.
inline const auto external_calendar_create = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user,
       const portus::Json& input) {
        const auto day = result.at("day").as_number(-1);
        const auto period = result.at("period").as_number(-1);
        return result.at("userId").as_string() == user && result.at("title") == input.at("title")
            && result.at("day") == input.at("day") && result.at("period") == input.at("period")
            && day >= 0 && day <= 6 && period >= 0 && period <= 10 && result.at("duration").as_number() >= 1
            && result.at("isPrivate").is_bool() && result.at("planId").is_null();
    });
}
