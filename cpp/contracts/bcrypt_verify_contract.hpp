// Domain: identity-access
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// A match is only possible for a well-formed 60-character $2a$, $2b$ or $2y$ hash.
inline const auto bcrypt_verify = augur::post_only(
    [](bool matched, std::string_view, std::string_view hash) {
        return !matched || (hash.size() == 60 && hash.starts_with("$2") && hash.at(3) == '$' && hash.at(6) == '$');
    });
}
