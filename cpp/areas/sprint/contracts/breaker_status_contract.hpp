// Domain: autonomous-sprint
#pragma once
#include "augur/contract_runtime.hpp"
#include "../autonomous/breaker.hpp"

namespace actio::contracts {
inline const auto breaker_status = augur::post_only(
    [](const sprint::Breaker& result, const std::optional<int>& status) {
        return (result == sprint::Breaker::Allowed) == (status == 200)
            && (result == sprint::Breaker::Open) == (status == 409);
    });
}
