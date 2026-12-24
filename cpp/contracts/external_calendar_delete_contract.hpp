// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// Removal answers Node's single message.
inline const auto external_calendar_delete = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user,
       std::string_view event) {
        return !user.empty() && !event.empty() && result == portus::Json::object({{"message", "Event deleted"}});
    });
}
