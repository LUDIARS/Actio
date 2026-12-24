// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto public_issue_bounties = augur::post_only(
    [](const portus::Json& result, const portus::Json& payload, std::string_view project) {
        if (!payload.at("reports").is_array()
            || (payload.find("project") && payload.at("project").as_string() != project)) return result.is_null();
        if (!result.is_array()) return false;
        for (const auto& row : result.items()) {
            if (row.members().size() != 9 || row.at("reportId").as_string().empty()
                || row.at("title").as_string().empty()) return false;
            for (const auto* key : {"summary", "severity", "status", "publicName", "rewardTokens",
                                    "receivedAt", "deployedAt"})
                if (!row.find(key)) return false;
        }
        return true;
    });
}
