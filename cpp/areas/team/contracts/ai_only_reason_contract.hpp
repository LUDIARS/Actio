// Domain: notification-delivery
#pragma once
#include <algorithm>
#include <optional>
#include <string>
#include <vector>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// Only a notification whose recipients are all AI members is held back, and it says why.
inline const auto ai_only_reason = augur::post_only(
    [](const std::optional<std::string>& reason, const std::vector<std::string>& recipients) {
        const bool aiOnly = !recipients.empty()
            && std::ranges::all_of(recipients, [](const std::string& id) { return id.starts_with("ai:"); });
        return aiOnly == reason.has_value() && (!reason || !reason->empty());
    });
}
