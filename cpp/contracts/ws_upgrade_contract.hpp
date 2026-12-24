// Domain: realtime-channel
#pragma once
#include <optional>
#include "actio/local_access.hpp"
#include "actio/local_owner.hpp"
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
inline const auto ws_upgrade_contract = augur::post_only(
    [](const std::optional<portus::Json>& result, bool localMode,
       const portus::RequestHead& request, std::string_view peer) {
        portus::RequestContext context;
        context.path = "/ws";
        context.headers = request.headers;
        context.remote_addr = peer;
        const bool admitted = localMode && allowsLocalOwner(context);
        return result.has_value() == admitted
            && (!result || result->at("id").as_string() == local_owner_id);
    });
}
