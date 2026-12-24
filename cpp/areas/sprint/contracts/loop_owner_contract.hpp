// Domain: autonomous-sprint
#pragma once
#include "augur/contract_runtime.hpp"
#include "../autonomous/loop.hpp"

namespace actio::contracts {
inline const auto loop_owner = augur::post_only(
    [](const bool& result, const std::optional<std::string>& client, std::string_view bound) {
        return result == (client.has_value() && !client->empty() && *client == bound);
    });
}
