// Domain: identity-access
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "../deployment.hpp"

namespace actio::contracts {
// A tunnel request always arrives from this PC, for the public host, and never from a foreign origin.
inline const auto tunnel_request = augur::post_only(
    [](bool tunnel, std::string_view peer, const portus::Headers& headers, const access::CfAccess& access) {
        if (!tunnel) return true;
        const auto* origin = headers.find("origin");
        return !peer.empty() && headers.count("host") == 1 && (!origin || *origin == access.publicOrigin)
            && headers.get("sec-fetch-site", "none") != "cross-site" && headers.get("sec-fetch-mode") != "no-cors";
    });
}
