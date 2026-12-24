// Domain: identity-access
#include "deployment.hpp"
#include <algorithm>
#include <stdexcept>
#include "local_request.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:9dcfcf27 */
#include "contracts/tunnel_request_contract.hpp" /* augur-inject:contract-predicate:42d27cbd */
#include "contracts/public_read_contract.hpp" /* augur-inject:contract-predicate:91a84eeb */

namespace actio::access {
namespace {
constexpr std::string_view alphanumeric = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

std::string trimmed(const Setting& setting, const char* key) {
    const auto value = setting(key);
    return std::string(portus::trim(value));
}

std::string withoutTrailingSlashes(std::string value) {
    while (value.ends_with('/')) value.pop_back();
    return value;
}

bool readTunnelLogin(const Setting& setting) {
    const auto mode = trimmed(setting, "ACTIO_TUNNEL_AUTH");
    if (mode.empty() || mode == "cf-access") return false;
    if (mode != "cernere") throw std::invalid_argument("ACTIO_TUNNEL_AUTH must be cf-access or cernere");
    return true;
}

std::string readTeamDomain(const Setting& setting) {
    constexpr std::string_view suffix = ".cloudflareaccess.com";
    auto domain = portus::to_lower(trimmed(setting, "ACTIO_CF_ACCESS_TEAM_DOMAIN"));
    const auto team = std::string_view(domain).substr(0, domain.size() - std::min(domain.size(), suffix.size()));
    if (!domain.ends_with(suffix) || team.empty()
        || team.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string_view::npos)
        throw std::invalid_argument("ACTIO_CF_ACCESS_TEAM_DOMAIN must be <team>.cloudflareaccess.com "
                                    "when Cloudflare is enabled in local mode");
    return domain;
}

std::vector<std::string> readAudiences(const Setting& setting) {
    std::vector<std::string> audiences;
    for (const auto& item : portus::split(setting("ACTIO_CF_ACCESS_AUD"), ',')) {
        const auto audience = portus::trim(item);
        if (audience.empty()) continue;
        if (audience.find_first_not_of(alphanumeric) != std::string_view::npos)
            throw std::invalid_argument("ACTIO_CF_ACCESS_AUD must be Access application AUD tags");
        audiences.emplace_back(audience);
    }
    return audiences;
}

std::optional<CfAccess> readCfAccess(const Setting& setting) {
    const auto flag = trimmed(setting, "ACTIO_CLOUDFLARE_ENABLED");
    if (flag.empty() || flag == "0") return std::nullopt;
    if (flag != "1") throw std::invalid_argument("ACTIO_CLOUDFLARE_ENABLED must be 0 or 1");
    CfAccess access;
    access.teamDomain = readTeamDomain(setting);
    access.audiences = readAudiences(setting);
    const auto origin = trimmed(setting, "ACTIO_CF_PUBLIC_ORIGIN");
    portus::Url url;
    if (!portus::parse_url(origin, url) || url.scheme != "https" || url.target != "/" || !url.userinfo.empty()
        || origin.find_first_of("?#@\\") != std::string::npos || isLocalUrl(origin))
        throw std::invalid_argument("ACTIO_CF_PUBLIC_ORIGIN must be a public https origin without a path");
    access.publicOrigin = url.origin();
    access.publicHost = url.host_header();
    access.login = readTunnelLogin(setting);
    return access;
}
}

Deployment readDeployment(const Setting& setting, bool localMode) {
    Deployment deployment;
    deployment.localMode = localMode;
    if (localMode) {
        requireLoopbackSettings(setting);
        deployment.cfAccess = readCfAccess(setting);
    }
    deployment.jwtSecret = setting("JWT_SECRET");
    deployment.cernereUrl = setting("CERNERE_URL");
    const auto frontend = setting("CERNERE_FRONTEND_URL");
    deployment.loginBase = withoutTrailingSlashes(frontend.empty() ? deployment.cernereUrl : frontend);
    const auto publicUrl = setting("ACTIO_PUBLIC_URL");
    deployment.pasetoAudience = withoutTrailingSlashes(
        publicUrl.empty() ? "http://localhost:" + setting("ACTIO_PORT") : publicUrl);
    portus::Url home;
    if (deployment.cfAccess && deployment.cfAccess->login) deployment.loginOrigin = deployment.cfAccess->publicOrigin;
    else if (portus::parse_url(deployment.pasetoAudience, home) && home.userinfo.empty()
             && (home.scheme == "https" || home.scheme == "http")) deployment.loginOrigin = home.origin();
    deployment.production = setting("NODE_ENV") == "production";
    return deployment;
}

void requireStartupSettings(const Deployment& deployment) {
    const bool login = deployment.cfAccess && deployment.cfAccess->login;
    if ((!deployment.localMode || login) && deployment.jwtSecret.empty())
        throw std::invalid_argument("JWT_SECRET is required for this deployment");
    if (login && deployment.cernereUrl.empty())
        throw std::invalid_argument("CERNERE_URL is required when ACTIO_TUNNEL_AUTH is cernere");
}

bool isTunnelRequest(std::string_view peer, const portus::Headers& headers, const CfAccess& access) { return ::augur::invoke_observed(::augur::ContractSpec{"C-102", "09b12fb5", "areas/access/deployment.cpp:102", 0.01}, actio::contracts::tunnel_request, [&]() -> bool { /* augur-inject:contract-wrap:09b12fb5 */
    if (!isLoopbackAddress(peer) || headers.count("host") != 1 || headers.count("origin") > 1
        || portus::to_lower(headers.get("host")) != access.publicHost) return false;
    const auto* origin = headers.find("origin");
    return (!origin || *origin == access.publicOrigin) && isSameOriginFetch(headers);
}, peer, headers, access); /* augur-inject:contract-end:09b12fb5 */ }

bool isPublicRead(std::string_view method, std::string_view path) { return ::augur::invoke_observed(::augur::ContractSpec{"C-103", "d088d5c6", "areas/access/deployment.cpp:109", 0.01}, actio::contracts::public_read, [&]() -> bool { /* augur-inject:contract-wrap:d088d5c6 */
    return (method == "GET" || method == "HEAD") && (path == "/api/public/issues" || path == "/public/issues");
}, method, path); /* augur-inject:contract-end:d088d5c6 */ }
}
