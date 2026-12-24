// Domain: notification-delivery
#pragma once
#include <string>
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// The body stays whole between two fences.
inline const auto apply_code_block = augur::post_only(
    [](const std::string& text, const std::string& body, std::string_view, std::string_view platform) {
        const std::string fence = platform == "line" ? "---" : "```";
        return text.starts_with(fence) && text.ends_with('\n' + body + '\n' + fence);
    });
}
