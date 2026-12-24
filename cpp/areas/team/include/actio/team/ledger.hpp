// Domain: team-management
#pragma once
// Concordia's change ledger (POST {CONCORDIA_URL}/v1/management/events). Ancillary to every caller: it never
// delays an answer and never fails one.
#include <string_view>
#include "actio/area.hpp"

namespace actio::team {
// Send one event after the answer has gone out. JSON null is outside the ledger and does nothing; an unset
// CONCORDIA_URL, an unreachable service or a non-2xx answer only leaves a warning.
void recordLedgerEvent(Services& services, portus::Json event);

// The event for a task whose status changed, or null when the status is the same or the task has no Concordia
// project. Both arguments are tasks in the API's camelCase shape. origin is "human", "ai" or "system".
portus::Json taskStatusLedgerEvent(const portus::Json& before, const portus::Json& after, std::string_view origin);
}
