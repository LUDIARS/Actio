// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// The list answers {events} and each item carries Node's 12 fields without userId or planId.
inline const auto external_calendar_list = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user) {
        if (user.empty() || !result.at("events").is_array()) return false;
        for (const auto& event : result.at("events").items()) {
            if (event.members().size() != 12 || event.find("userId") || event.find("planId")) return false;
        }
        return true;
    });
}
