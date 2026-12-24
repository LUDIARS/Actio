// Domain: task-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto issue_comment_created = augur::post_only(
    [](const portus::Json& result, std::string_view id, std::string_view author, const portus::Json& input) {
        return result.members().size() == 5 && !id.empty() && result.at("id") == portus::Json(id)
            && result.at("targetType") == input.at("targetType") && result.at("targetId") == input.at("targetId")
            && result.at("authorId").as_string() == author && result.at("body") == input.at("body");
    });
}
