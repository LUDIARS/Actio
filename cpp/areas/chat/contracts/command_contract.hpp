// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::chat::contracts {
// Only a message holding one of the explicit commands opens an intake, and only with text it contains.
inline const auto backlog_command = augur::post_only(
    [](const std::optional<std::string>& text, std::string_view content) {
        return !text || (content.contains(*text)
            && (content.contains("++バックログ") || content.contains("/backlog") || content.contains("/actio")));
    });
}
