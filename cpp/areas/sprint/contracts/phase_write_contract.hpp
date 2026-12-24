// Domain: sprint-human-gates
#pragma once
#include "augur/contract_runtime.hpp"
#include "../scrum_master/boundary.hpp"

namespace actio::contracts {
inline const auto phase_write = augur::post_only(
    [](const bool& result, std::string_view method, std::string_view path) {
        return !result || (path.starts_with("/api/teams/") && path.contains("/planning/sprints/")
            && ((method == "PUT" && path.ends_with("/phase/context"))
                || (method == "POST" && path.ends_with("/phase/decisions"))));
    });
}
