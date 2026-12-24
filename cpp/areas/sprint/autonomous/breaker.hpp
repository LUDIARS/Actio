// Domain: autonomous-sprint
#pragma once
#include <optional>
#include <string_view>
#include "actio/area.hpp"

namespace actio::sprint {
enum class Breaker { Allowed, Open, Unavailable };

// Only Concordia's 200 permits a start and only its 409 is a refusal. No answer is neither.
Breaker interpretBreakerStatus(std::optional<int> status);
// "allowed", "open" or "unavailable", as Node stores and compares it.
std::string_view breakerName(Breaker verdict);
// Ask Concordia whether new work may start. Never call it inside a transaction; it returns the lease first.
// `cancel` ends the wait when the caller has gone away.
Breaker checkSprintBreaker(Call& call, portus::FetchCancelFlag cancel = {});
}
