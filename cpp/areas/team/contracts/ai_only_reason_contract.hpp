// Domain: notification-delivery
#pragma once
#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// Only a notification whose recipients are all AI members is held back, and it says why.
inline const auto ai_only_reason = augur::post_only(
    [](const std::optional<std::string>& reason, std::span<const std::string> recipients) {
        const bool aiOnly = !recipients.empty()
            && std::ranges::all_of(recipients, [](const std::string& id) { return id.starts_with("ai:"); });
        return aiOnly == reason.has_value() && (!reason || !reason->empty());
    });
}
