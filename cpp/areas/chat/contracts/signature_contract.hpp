// Domain: chat-integration
#pragma once
#include <cstdint>
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::chat::contracts {
// An accepted interaction carries a full signature, a full key and a numeric time.
inline const auto discord_signature = augur::post_only(
    [](bool valid, std::string_view, std::string_view timestamp, std::string_view signature, std::string_view key, std::int64_t) {
        return !valid || (!timestamp.empty() && timestamp.find_first_not_of("0123456789") == std::string_view::npos
            && signature.size() == 128 && key.size() == 64);
    });
}
