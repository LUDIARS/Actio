// Domain: task-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "../src/db/issue_target.hpp"

namespace actio::contracts {
inline const auto issue_field_values = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const IssueTarget& target) {
        return issueRowsMatchTarget(result.at("values"), target);
    });
}
