// Domain: chat-integration
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::chat::contracts {
// A review without purpose, change or acceptance always asks at least one question, and never more than 20.
inline const auto intake_information = augur::post_only(
    [](const portus::Json& result, const portus::Json& review) {
        const auto asked = result.at("questions").items().size();
        const bool complete = !review.at("purpose").as_string().empty() && !review.at("change").as_string().empty()
            && !review.at("acceptance").items().empty();
        return asked <= 20 && (complete || asked > 0);
    });
}
