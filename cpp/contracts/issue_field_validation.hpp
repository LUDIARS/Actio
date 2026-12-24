// Domain: task-modules
#pragma once
#include <algorithm>
#include <cmath>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto issue_field_validation = augur::post_only(
    [](const std::string& error, const portus::Json& def, std::string_view target, const portus::Json& value) {
        const auto& type = def.at("type").as_string();
        const auto& scope = def.at("target").as_string();
        if (!def.is_object() || (scope != "both" && scope != target)) return !error.empty();
        if (value.is_null()) return error.empty() != def.at("required").as_bool();
        const auto allowed = [&](const portus::Json& item) {
            return item.is_string() && (!def.at("options").is_array()
                || std::ranges::any_of(def.at("options").items(), [&](const auto& option) {
                    return item == option.at("value");
                }));
        };
        if (type == "date") return !error.empty() || value.is_string();
        const bool valid = type == "json" || (type == "text" && value.is_string())
            || (type == "boolean" && value.is_bool())
            || (type == "number" && value.is_number() && std::isfinite(value.as_number()))
            || (type == "select" && allowed(value))
            || (type == "multi_select" && value.is_array() && std::ranges::all_of(value.items(), allowed));
        return error.empty() == valid;
    });
}
