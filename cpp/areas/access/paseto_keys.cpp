// Domain: identity-access
#include "paseto_keys.hpp"
#include <stdexcept>
#include "actio/log.hpp"
#include "portus/crypto.hpp"
#include "tokens.hpp"

namespace actio::access {
namespace {
constexpr int keysTimeoutMs = 10'000;
constexpr std::int64_t retryIntervalMs = 30'000;
}

void PasetoKeys::refresh(const Fetch& fetch, const std::string& cernereUrl) {
    auto base = cernereUrl;
    while (base.ends_with('/')) base.pop_back();
    try {
        portus::FetchRequest request;
        request.headers = {{"Accept", "*/*"}};
        request.timeout_ms = keysTimeoutMs;
        const auto response = fetch(base + "/.well-known/cernere-public-key", request);
        if (!response.ok()) throw std::runtime_error("HTTP " + std::to_string(response.status));
        const auto body = portus::Json::parse(response.body);
        const std::lock_guard lock(mutex_);
        for (const auto& entry : body.at("keys").items()) {
            const auto& id = entry.at("kid").as_string();
            std::string key;
            if (id.empty() || !portus::base64_decode(entry.at("public_key").as_string(), key) || key.size() != 32) continue;
            keys_.insert_or_assign(id, std::move(key));
        }
    } catch (const std::exception& error) {
        logWarn(std::string("[paseto] public key refresh failed: ") + error.what());
    }
}

void PasetoKeys::ensure(const Fetch& fetch, const std::string& cernereUrl, std::int64_t nowMs) {
    const std::lock_guard lock(refreshMutex_);
    {
        const std::lock_guard keys(mutex_);
        if (!keys_.empty()) return;
    }
    if (lastAttempt_ != 0 && nowMs - lastAttempt_ < retryIntervalMs) return;
    lastAttempt_ = nowMs;
    refresh(fetch, cernereUrl);
}

portus::Json PasetoKeys::verify(std::string_view token, std::string_view audience, std::int64_t nowMs) const {
    const std::lock_guard lock(mutex_);
    for (const auto& [id, key] : keys_) {
        auto claims = verifyPaseto(token, key, audience, nowMs);
        if (claims.is_null()) continue;
        const bool usable = claims.at("kind") == portus::Json("user_for_project") && !claims.at("sub").as_string().empty();
        return usable ? claims : portus::Json();
    }
    return {};
}
}
