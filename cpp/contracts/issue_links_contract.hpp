// Domain: task-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "../src/db/issue_target.hpp"

namespace actio::contracts {
inline const auto issue_links = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const IssueTarget& target) {
        if (!result.at("outgoing").is_array() || !result.at("incoming").is_array()) return false;
        for (const auto& link : result.at("outgoing").items())
            if (link.at("fromType") != portus::Json(target.type) || link.at("fromId") != portus::Json(target.id))
                return false;
        for (const auto& link : result.at("incoming").items())
            if (link.at("toType") != portus::Json(target.type) || link.at("toId") != portus::Json(target.id))
                return false;
        return true;
    });
}
