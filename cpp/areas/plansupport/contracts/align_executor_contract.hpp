// Domain: external-modules
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// A task whose assignee is an AI member is executed by that AI. The result type is a template so that this header
// does not depend on the area's own headers.
inline const auto align_executor = augur::post_only(
    [](const auto& result, std::string_view assignee, std::string_view, const auto&) {
        return !assignee.starts_with("ai:") || assignee.size() == 3 || (result.type == "ai" && result.ai == assignee.substr(3));
    });
}
