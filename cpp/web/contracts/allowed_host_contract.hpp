// Domain: web-frontend
#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include "augur/contract_runtime.hpp"

namespace actio::web { std::string hostnameOf(std::string_view host); }

namespace actio::contracts {
// A request without a Host is always refused; loopback names and configured hosts always pass.
inline const auto allowed_host_contract = augur::post_only(
    [](bool accepted, std::string_view host, const std::vector<std::string>& allowed) {
        const auto name = web::hostnameOf(host);
        if (name.empty()) return !accepted;
        return accepted || (name != "localhost" && name != "127.0.0.1" && name != "::1" && std::ranges::find(allowed, name) == allowed.end());
    });
}
