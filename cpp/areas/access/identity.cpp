// Domain: identity-access
#include "actio/access/identity.hpp"
#include <stdexcept>
#include "actio/local_access.hpp"
#include "actio/local_owner.hpp"
#include "actio/log.hpp"
#include "portus/http_cookie.hpp"
#include "portus/util.hpp"
#include "state.hpp"

namespace actio::access {
namespace {
using portus::Json;
constexpr const char* tokenCookie = "actio_token";
constexpr auto auditTimeout = std::chrono::seconds(15);

// Every caller needs the signing keys, so one who hangs up does not end their fetch.
portus::FetchResponse fetchKeys(const Services& services, const std::string& url, portus::FetchRequest request) {
    request.cancel = services.stopFlag();
    return services.fetch(url, request);
}

Principal localOwner(Access access) {
    const auto profile = localOwnerProfile();
    return {std::string(local_owner_id), profile.at("name").as_string(), "", "general", access};
}

// Where a request stands before any token is read.
struct Boundary {
    enum class Kind { Refused, Loopback, Visitor, Assertion } kind = Kind::Refused;
    std::string assertion;
};

Boundary inspect(const Deployment& deployment, const portus::RequestContext& request) {
    using Kind = Boundary::Kind;
    if (!deployment.localMode || isPublicRead(request.method, request.path)) return {Kind::Visitor, {}};
    if (allowsLocalOwner(request)) return {Kind::Loopback, {}};
    if (!deployment.cfAccess || !isTunnelRequest(request.remote_addr, request.headers, *deployment.cfAccess)) return {};
    const auto header = request.headers.get("cf-access-jwt-assertion");
    std::string assertion(portus::trim(header));
    if (deployment.cfAccess->login) return {Kind::Visitor, std::move(assertion)};
    if (assertion.empty()) return {};
    return {Kind::Assertion, std::move(assertion)};
}

std::string readToken(const portus::Headers& headers) {
    if (const auto* authorization = headers.find("authorization"); authorization && authorization->starts_with("Bearer "))
        return authorization->substr(7);
    return portus::get_cookie(headers, tokenCookie).value_or("");
}

std::string textOr(const Json& value, const char* fallback) { return value.is_string() ? value.as_string() : fallback; }

// Node reads `sub ?? userId`. An ID PostgreSQL cannot store identifies nobody, and no token of a person names a service.
std::string userId(const Json& claims) {
    const auto& subject = claims.at("sub");
    const auto& id = (subject.is_null() ? claims.at("userId") : subject).as_string();
    return id.contains('\0') || id == "anonymous" || isServiceId(id) ? std::string() : id;
}

Principal tokenPrincipal(UserDirectory::User user) {
    return {std::move(user.id), std::move(user.name), std::move(user.email), std::move(user.role), Access::Token};
}

Principal readPrincipal(AccessState& state, const std::string& token) {
    const auto now = portus::now_ms();
    const auto& deployment = state.deployment;
    if (token.starts_with("v4.public.") && !deployment.cernereUrl.empty()) {
        const auto services = state.requireServices();
        state.pasetoKeys.ensure([&](const std::string& url, const portus::FetchRequest& request) {
            return fetchKeys(*services, url, request);
        }, deployment.cernereUrl, now);
        const auto claims = state.pasetoKeys.verify(token, deployment.pasetoAudience, now);
        if (const auto id = userId(claims); !id.empty())
            return tokenPrincipal(state.sessions.reconcile(
                {id, claims.at("displayName").as_string(), "", textOr(claims.at("role"), "general")}));
    }
    const auto claims = verifyServiceToken(token, deployment.jwtSecret, now / 1000);
    const auto id = userId(claims);
    if (id.empty()) return {};
    return tokenPrincipal(state.sessions.reconcile(
        {id, claims.at("name").as_string(), claims.at("email").as_string(), textOr(claims.at("role"), "general")}));
}

// With ACTIO_TUNNEL_AUTH=cernere the assertion only feeds the log and never delays or refuses a request.
void auditVisitor(const std::shared_ptr<AccessState>& state, std::string assertion) {
    if (assertion.empty() || !state->firstSight(assertion)) return;
    state->requireServices()->defer("tunnel-audit", auditTimeout, [state, assertion = std::move(assertion)](Call&) {
        if (const auto visitor = state->verifier->verify(assertion); visitor && !visitor->email.empty())
            state->auditTunnel("tunnel-access", visitor->email);
    });
}
}

void AccessState::configure(Deployment value) {
    deployment = std::move(value);
    if (!deployment.cfAccess) return;
    // Look the fetcher up per call, so a later replacement counts.
    verifier = std::make_unique<AccessVerifier>(*deployment.cfAccess,
        [owner = services](const std::string& url, const portus::FetchRequest& request) {
            const auto target = owner.lock();
            if (!target) throw portus::FetchError("shutting down");
            return fetchKeys(*target, url, request);
        }, portus::now_ms);
}

std::shared_ptr<Services> AccessState::requireServices() const {
    auto target = services.lock();
    if (!target) throw std::logic_error("services are gone");
    return target;
}

void AccessState::auditTunnel(const char* label, const std::string& email) {
    const std::lock_guard lock(auditMutex_);
    const auto& name = email.empty() ? std::string("(no email: service token)") : email;
    if (audited_.insert(name).second) logInfo(std::string("[") + label + "] via=cf-access email=" + name);
}

bool AccessState::firstSight(const std::string& assertion) {
    const std::lock_guard lock(auditMutex_);
    if (seen_.size() >= 1024) seen_.clear();
    return seen_.insert(std::hash<std::string>{}(assertion)).second;
}

Principal AccessIdentity::confirmOwner(const std::string& assertion) {
    const auto visitor = state_->verifier ? state_->verifier->verify(assertion) : std::nullopt;
    if (!visitor) return {};
    state_->auditTunnel("local-access", visitor->email);
    return localOwner(Access::CfAccess);
}

bool AccessIdentity::admit(const portus::RequestContext& request) {
    const auto boundary = inspect(state_->deployment, request);
    if (boundary.kind != Boundary::Kind::Assertion) return boundary.kind != Boundary::Kind::Refused;
    return !confirmOwner(boundary.assertion).anonymous();
}

Principal AccessIdentity::resolve(const portus::RequestContext& request) {
    // In local mode a service works as the owner of this PC, like any other process here.
    if (const auto& service = request.state.at(service_caller_state); !state_->deployment.localMode && service.is_string())
        return {std::string(service_id_prefix) + service.as_string(), service.as_string(), "", "general", Access::Service};
    auto boundary = inspect(state_->deployment, request);
    if (boundary.kind == Boundary::Kind::Loopback) return localOwner(Access::Loopback);
    if (boundary.kind == Boundary::Kind::Assertion) {
        if (auto owner = confirmOwner(boundary.assertion); !owner.anonymous()) return owner;
        boundary.kind = Boundary::Kind::Refused;
    }
    if (boundary.kind == Boundary::Kind::Refused) throw HttpReject(403, "local_access_required");
    auditVisitor(state_, std::move(boundary.assertion));
    const auto token = readToken(request.headers);
    return token.empty() ? Principal{} : readPrincipal(*state_, token);
}

AccessIdentity::Upgrade AccessIdentity::resolveUpgrade(const portus::RequestHead& head, std::string_view peer) {
    using Kind = Upgrade::Kind;
    portus::RequestContext request;
    request.method = head.method;
    request.path = "/ws";
    request.headers = head.headers;
    request.remote_addr = peer;
    auto boundary = inspect(state_->deployment, request);
    if (boundary.kind == Boundary::Kind::Refused) return {};
    if (boundary.kind == Boundary::Kind::Loopback) return {Kind::Admitted, localOwner(Access::Loopback), {}};
    if (boundary.kind == Boundary::Kind::Assertion) {
        if (!state_->verifier->keyKnown(boundary.assertion)) return {Kind::Unverified, {}, std::move(boundary.assertion)};
        auto owner = confirmOwner(boundary.assertion);
        return owner.anonymous() ? Upgrade{} : Upgrade{Kind::Admitted, std::move(owner), {}};
    }
    auditVisitor(state_, std::move(boundary.assertion));
    const auto token = portus::first_query_value(head.target, "token").value_or("");
    if (token.empty()) return {Kind::MissingToken, {}, {}};
    // Browsers put this token into the address. Only Actio's own service token is accepted here, never a PASETO.
    const auto claims = verifyServiceToken(token, state_->deployment.jwtSecret, portus::now_ms() / 1000);
    if (claims.is_null()) return {Kind::BadToken, {}, {}};
    const auto id = userId(claims);
    return {Kind::Admitted, {id.empty() ? "unknown" : id, textOr(claims.at("name"), "unknown"),
                             claims.at("email").as_string(), textOr(claims.at("role"), "general"), Access::Token}, {}};
}
}
