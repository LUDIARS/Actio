// Domain: chat-integration
#pragma once
#include <string>
#include "augur/contract_runtime.hpp"
#include "../outbox.hpp"

namespace actio::chat::contracts {
// A failed delivery is never queued again by itself: it is refused, or its outcome is unknown.
inline const auto delivery_failure = augur::post_only(
    [](const std::string& state, const DeliveryFailure& failure) { return state == (failure.refused ? "failed" : "unknown"); });
}
