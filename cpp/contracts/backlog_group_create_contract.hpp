// Domain: sprint-human-gates
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto backlog_group_create = augur::post_only(
    [](const std::string& result, const portus::DbConnection&, portus::DbDeadline, std::string_view,
       std::string_view team, const portus::Json& input) {
        return !team.empty() && input.at("tasks").items().size() >= 2
            && result.size() == 36 && result[14] == '4';
    });
}
