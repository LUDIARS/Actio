// Domain: identity-access
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// Only reading the public issue list stays outside the local boundary; no write ever does.
inline const auto public_read = augur::post_only(
    [](bool open, std::string_view method, std::string_view path) {
        return open == ((method == "GET" || method == "HEAD") && (path == "/api/public/issues" || path == "/public/issues"));
    });
}
