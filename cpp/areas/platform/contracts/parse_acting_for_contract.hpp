// Domain: administration
#pragma once
#include <optional>
#include <string>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// Only `discord:` or `slack:` with 1 to 64 plain characters reaches the activity log.
inline const auto parse_acting_for_contract = augur::post_only(
    [](const std::optional<std::string>& claim, const std::string&) {
        if (!claim) return true;
        const auto prefix = claim->starts_with("discord:") ? 8 : claim->starts_with("slack:") ? 6 : claim->size();
        const auto user = claim->substr(prefix);
        return !user.empty() && user.size() <= 64
            && user.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos;
    });
}
