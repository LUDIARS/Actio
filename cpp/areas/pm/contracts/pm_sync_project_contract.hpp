// Domain: project-management
#pragma once
#include <algorithm>
#include <initializer_list>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_sync_project = augur::post_only([](const portus::Json& result, const auto&, const auto&) {
    const bool counted = std::ranges::all_of(std::initializer_list<const char*>{"created", "updated", "closed", "unchanged", "conflicts"},
        [&](const char* field) { return result.at(field).is_number() && result.at(field).as_number() >= 0; });
    return counted && result.at("errors").is_array() && result.at("attemptedAt").is_string()
        && result.at("attemptedAt").as_string() <= result.at("finishedAt").as_string();
});
}
