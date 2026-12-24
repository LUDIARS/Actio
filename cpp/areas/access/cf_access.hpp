// Domain: identity-access
#pragma once
#include <map>
#include <mutex>
#include "deployment.hpp"
#include "tokens.hpp"

namespace actio::access {
// Verifies Cf-Access-Jwt-Assertion against the team's published keys.
// Callable from any thread; only a caller that needs an unknown key waits for the download.
// Thread-safety: thread-safe
class AccessVerifier {
public:
    using Clock = std::function<std::int64_t()>;  // milliseconds since the epoch
    AccessVerifier(const CfAccess& access, Fetch fetch, Clock now);

    struct Identity { std::string email; };  // lower case; empty for a service token
    // Nullopt refuses. Unavailable certificates refuse as well.
    std::optional<Identity> verify(std::string_view assertion);
    // True when verify would not need the network. The WebSocket upgrade asks this on the event loop.
    bool keyKnown(std::string_view assertion) const;

private:
    PublicKey findKey(const std::string& id) const;
    void refresh(const std::string& wanted);

    const AccessExpectation expected_;
    const std::string certsUrl_;
    const Fetch fetch_;
    const Clock now_;
    mutable std::mutex keysMutex_;
    std::map<std::string, PublicKey> keys_;
    std::mutex refreshMutex_;
    std::optional<std::int64_t> lastFetch_;
};
}
