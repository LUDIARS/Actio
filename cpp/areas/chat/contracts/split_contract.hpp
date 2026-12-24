// Domain: external-modules
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "augur/contract_runtime.hpp"
#include "write_input.hpp"

namespace actio::chat::contracts {
// The pieces are the whole text in order, each within the limit.
inline const auto chat_pieces = augur::post_only(
    [](const std::vector<std::string>& parts, std::string_view text, std::size_t limit) {
        std::string whole;
        for (const auto& part : parts) {
            if (utf16Length(part) > limit) return false;
            whole += part;
        }
        return !parts.empty() && whole == text;
    });
}
