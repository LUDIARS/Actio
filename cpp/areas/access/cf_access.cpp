// Domain: identity-access
#include "cf_access.hpp"
#include "portus/util.hpp"

#include <stdexcept>

namespace actio::access {
namespace {
using portus::Json;
// Unknown key IDs must not make Actio download the certificates over and over.
constexpr std::int64_t refetchIntervalMs = 30'000;
constexpr int certsTimeoutMs = 10'000;

std::map<std::string, PublicKey> readKeys(const Json& body) {
    if (!body.at("keys").is_array()) throw std::runtime_error("Cloudflare Access certs are malformed");
    std::map<std::string, PublicKey> keys;
    for (const auto& jwk : body.at("keys").items()) {
        if (jwk.at("kid").is_string() && jwk.at("kty") == Json("RSA"))
            keys.insert_or_assign(jwk.at("kid").as_string(), readRsaJwk(jwk));
    }
    return keys;
}
}

AccessVerifier::AccessVerifier(const CfAccess& access, Fetch fetch, Clock now)
    : expected_{"https://" + access.teamDomain, access.audiences},
      certsUrl_(expected_.issuer + "/cdn-cgi/access/certs"), fetch_(std::move(fetch)), now_(std::move(now)) {}

PublicKey AccessVerifier::findKey(const std::string& id) const {
    const std::lock_guard lock(keysMutex_);
    const auto found = keys_.find(id);
    return found == keys_.end() ? nullptr : found->second;
}

void AccessVerifier::refresh(const std::string& wanted) {
    const std::lock_guard lock(refreshMutex_);
    if (findKey(wanted)) return;  // another caller fetched it meanwhile
    const auto now = now_();
    if (lastFetch_ && now - *lastFetch_ < refetchIntervalMs) return;
    lastFetch_ = now;
    try {
        portus::FetchRequest request;
        request.timeout_ms = certsTimeoutMs;
        const auto response = fetch_(certsUrl_, request);
        if (!response.ok()) return;
        auto keys = readKeys(Json::parse(response.body));
        const std::lock_guard keysLock(keysMutex_);
        keys_ = std::move(keys);
    } catch (const std::exception&) {
        // Certificates unavailable: the caller finds no key and refuses, rather than trusting the header.
    }
}

std::optional<AccessVerifier::Identity> AccessVerifier::verify(std::string_view assertion) {
    const auto jwt = parseJwt(assertion);
    const auto id = jwt ? jwt->header.at("kid").as_string() : std::string();
    if (id.empty()) return std::nullopt;
    auto key = findKey(id);
    if (!key) {
        refresh(id);
        key = findKey(id);
    }
    const auto claims = verifyAccessAssertion(*jwt, key, expected_, now_() / 1000);
    if (claims.is_null()) return std::nullopt;
    return Identity{portus::to_lower(claims.at("email").as_string())};
}

bool AccessVerifier::keyKnown(std::string_view assertion) const {
    const auto jwt = parseJwt(assertion);
    return !jwt || findKey(jwt->header.at("kid").as_string()) != nullptr;
}
}
