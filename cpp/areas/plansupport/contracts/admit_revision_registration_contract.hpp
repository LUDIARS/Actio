// Domain: planning-support
#pragma once
#include <optional>
#include <string>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// Only resolved or rejected revision tasks are refused.
inline const auto admit_revision_registration = augur::post_only(
    [](const std::optional<std::string>& result, const portus::Json& task) {
        const auto& status = task.at("status").as_string();
        return result.has_value() == (status == "resolved" || status == "rejected");
    });
}
