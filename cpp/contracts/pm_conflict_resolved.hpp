// Domain: project-management
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_conflict_resolved = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline,
       std::string_view id, const portus::Json& input) {
        return result.at("conflictId").as_string() == id
            && result.at("resolution") == input.at("resolution")
            && result.at("resolvedData").members().size() == 9
            && result.at("dirty").is_bool()
            && (input.at("resolution") != "force_external" || !result.at("dirty").as_bool());
    });
}
