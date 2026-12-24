// Domain: group-collaboration
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// An accepted module list is an array of strings.
inline const auto require_modules = augur::post_only(
    [](const portus::Json& modules, const portus::Json&) {
        for (const auto& id : modules.items()) {
            if (!id.is_string()) return false;
        }
        return modules.is_array();
    });
}
