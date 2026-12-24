// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// Every submitted column reads back as sent, and the event stays with its user.
inline const auto external_calendar_update = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user,
       std::string_view event, const portus::Json& input) {
        if (result.at("id").as_string() != event || result.at("userId").as_string() != user) return false;
        for (const auto* key : {"title", "description", "day", "period", "duration", "startTime", "endTime",
                                "eventType", "isPrivate"}) {
            const auto* sent = input.find(key);
            if (sent && result.at(key) != *sent) return false;
        }
        return true;
    });
}
