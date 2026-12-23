#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "actio/area.hpp"

namespace actio::access {
// Cloudflare Access in front of a local deployment (src/auth/local-mode-policy.ts CfAccessConfig).
struct CfAccess {
    std::string teamDomain;
    std::vector<std::string> audiences;  // empty: the Access policy alone decides who passes
    std::string publicOrigin;
    std::string publicHost;              // with the port unless it is the default
    bool login = false;                  // ACTIO_TUNNEL_AUTH=cernere: visitors sign in instead of being the owner
};

// Everything that decides who a caller is. Read once at startup, so a refreshed secret can never turn a public
// listener into a local one.
struct Deployment {
    bool localMode = false;
    std::optional<CfAccess> cfAccess;
    std::string jwtSecret;
    std::string cernereUrl;
    std::string loginBase;        // CERNERE_FRONTEND_URL, or CERNERE_URL
    std::string pasetoAudience;   // ACTIO_PUBLIC_URL, or this listener
    // Where Cernere sends a browser back to, without a path. Empty when no usable address is configured.
    std::string loginOrigin;
    bool production = false;

    // Node's isCompositeEnabled: signing in through Cernere is configured.
    bool loginEnabled() const { return !cernereUrl.empty() && !jwtSecret.empty(); }
};

// Throws std::invalid_argument for an inconsistent deployment. The message names the key, never its value.
Deployment readDeployment(const Setting& setting, bool localMode);
// The values Node refuses to start without (src/index.ts).
void requireStartupSettings(const Deployment& deployment);

// The shape of a request that came through cloudflared on this PC to the public host. Identifies nobody.
bool isTunnelRequest(std::string_view peer, const portus::Headers& headers, const CfAccess& access);
// Reading the public issue list, as data or as a page: all that stays reachable outside the local boundary.
bool isPublicRead(std::string_view method, std::string_view path);
}
