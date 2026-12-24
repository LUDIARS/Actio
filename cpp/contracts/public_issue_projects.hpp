// Domain: external-modules
#pragma once
#include <set>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto public_issue_projects = augur::post_only(
    [](const portus::Json& result, const portus::Json& payload, std::string_view project) {
        auto seen = std::set<std::string>();
        const auto& codes = payload.at("projects").is_array() ? payload.at("projects") : payload.at("codes");
        if (!result.is_array() || (!codes.is_array() && !result.items().empty())) return false;
        for (const auto& code : result.items()) {
            if ((!project.empty() && code.as_string() != project) || !seen.insert(code.as_string()).second)
                return false;
            bool present = false;
            for (const auto& source : codes.items())
                present |= code == (source.is_object() ? source.at("code") : source);
            if (!present) return false;
        }
        return true;
    });
}
