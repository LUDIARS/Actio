// Domain: web-frontend
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// Only the backend's own prefixes leave this process, each ending at a path separator.
inline const auto proxied_path_contract = augur::post_only([](bool proxied, std::string_view path) {
    const auto first = path.substr(0, path.find('/', 1));
    return proxied == (first == "/api" || first == "/ws" || first == "/.well-known");
});
}
