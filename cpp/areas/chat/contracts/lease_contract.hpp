// Domain: external-modules
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "../records.hpp"

namespace actio::chat::contracts {
// Another holder's lease can only be taken once it has expired.
inline const auto chat_lease = augur::post_only(
    [](bool available, const Lease& current, std::string_view owner, std::string_view now) {
        return available == (current.owner == owner || current.expiresAt <= now);
    });
}
