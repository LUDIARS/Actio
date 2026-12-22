#pragma once
#include "actio/local_access.hpp"
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// The owner is always at this PC: directly, or behind cloudflared with an Access assertion.
inline const auto local_owner_request = augur::post_only([](bool owner, const portus::RequestContext& request) {
    return !owner || allowsLocalOwner(request)
        || (!request.remote_addr.empty() && !request.headers.get("cf-access-jwt-assertion").empty());
});
}
