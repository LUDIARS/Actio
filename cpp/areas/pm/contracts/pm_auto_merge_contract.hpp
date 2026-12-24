// Domain: project-management
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_auto_merge = augur::post_only([](const portus::Json& result, const auto&, std::string_view conflict) {
    const auto& resolution = result.at("resolution");
    return result.at("conflictId").as_string() == conflict && result.at("dirty").is_bool()
        && (resolution == portus::Json("claude_merge") || resolution == portus::Json("auto_field_merge"))
        && result.at("resolvedData").members().size() == 9;
});
}
