// Domain: realtime-channel
#include "upgrade.hpp"
#include "actio/local_access.hpp"
#include "actio/local_owner.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:3291dafa */
#include "../../contracts/ws_upgrade_contract.hpp" /* augur-inject:contract-predicate:19bc9823 */

namespace actio {
std::optional<portus::Json> authorizeWebSocket(bool localMode, const portus::RequestHead& request,
                                               std::string_view peer) { return ::augur::invoke_observed(::augur::ContractSpec{"C-65", "4edb950c", "src/ws/upgrade.cpp:7"}, actio::contracts::ws_upgrade_contract, [&]() -> std::optional<portus::Json> { /* augur-inject:contract-wrap:4edb950c */
    portus::RequestContext context;
    context.path = "/ws";
    context.headers = request.headers;
    context.remote_addr = peer;
    if (!localMode || !allowsLocalOwner(context)) return std::nullopt;
    return localOwnerProfile();
}, localMode, request, peer); /* augur-inject:contract-end:4edb950c */ }

portus::Json sessionProfile(const Principal& principal) {
    auto profile = portus::Json::object({
        {"id", principal.id}, {"name", principal.name}, {"email", principal.email}, {"role", principal.role},
        {"access", principal.access == Access::Loopback ? "loopback"
                 : principal.access == Access::CfAccess ? "cf-access" : "token"}});
    if (principal.localOwner()) profile.set("localMode", true);
    return profile;
}

Principal sessionPrincipal(const portus::Json& profile) {
    const auto& access = profile.at("access").as_string();
    return {profile.at("id").as_string(), profile.at("name").as_string(), profile.at("email").as_string(),
            profile.at("role").as_string(),
            access == "loopback" ? Access::Loopback : access == "cf-access" ? Access::CfAccess : Access::Token};
}

std::optional<portus::Json> admitWebSocket(access::AccessIdentity& identity, const portus::RequestHead& request,
                                           std::string_view peer) {
    using Kind = access::AccessIdentity::Upgrade::Kind;
    const auto upgrade = identity.resolveUpgrade(request, peer);
    switch (upgrade.kind) {
    case Kind::Admitted:
        return sessionProfile(upgrade.principal);
    case Kind::MissingToken:
        return portus::Json::object({{"refuse", "auth_required"}, {"message", "Missing token"}});
    case Kind::BadToken:
        return portus::Json::object({{"refuse", "auth_failed"}, {"message", "Authentication failed"}});
    case Kind::Unverified:
        return portus::Json::object({{"assertion", upgrade.assertion}});
    case Kind::Refused:
        break;
    }
    return std::nullopt;
}
}
