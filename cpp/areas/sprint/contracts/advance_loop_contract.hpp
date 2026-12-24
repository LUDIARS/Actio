// Domain: autonomous-sprint
#pragma once
#include "augur/contract_runtime.hpp"
#include "../terpsichore/autonomous/step.hpp"

namespace actio::contracts {
inline const auto advance_loop = augur::post_only(
    [](const bool& result, std::string_view status, std::string_view effect, const std::optional<sprint::Breaker>& breaker) {
        if (status != "running") return !result;
        return result == (effect == "observe" || breaker == sprint::Breaker::Allowed);
    });
}
