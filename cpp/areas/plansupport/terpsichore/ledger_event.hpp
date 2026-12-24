// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include "portus/json.hpp"

namespace actio::plansupport {
// The change-ledger entry of one batch, or null when the project is not a Concordia code.
// `accepted` is false when the outcome of the send is unknown.
portus::Json sprintDecisionEvent(const portus::Json& record, const std::string& callName, const portus::Json& tasks, bool accepted,
                                 const std::optional<std::string>& run);
}
