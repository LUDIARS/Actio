// Domain: task-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// Null stays null, and every accepted deadline is a UTC text on a whole second.
inline const auto task_deadline = augur::post_only([](const portus::Json& result, const portus::Json& value) {
    if (value.is_null() || result.is_null()) return value.is_null() && result.is_null();
    return (value.is_number() || value.is_string()) && result.as_string().size() == 24 && result.as_string().ends_with(".000Z");
});
}
