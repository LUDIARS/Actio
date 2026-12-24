// Domain: identity-access
#pragma once
// Signing in within one window: Actio sends the browser to Cernere, and Cernere sends it back with a one-time code
// (spec/feature/cernere-redirect-login.md).
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string>

namespace actio::access {
// The logins that are under way. The verifier stays in this process; the browser holds a key to its own login and
// Cernere carries the state between them. A restart forgets them, and the reader presses the button again.
// Thread-safety: thread-safe
class PendingLogins {
public:
    static constexpr std::int64_t lifetimeMs = 10 * 60 * 1000;
    static constexpr std::size_t capacity = 10'000;

    struct Started { std::string state, browser, challenge; };
    // All three are fresh random values, `challenge` being the S256 of a verifier that is not handed out.
    Started start(std::int64_t nowMs);
    // The verifier, once, for the browser that started this login. Any attempt uses the state up.
    std::optional<std::string> finish(const std::string& state, const std::string& browser, std::int64_t nowMs);

private:
    struct Login { std::string browser, verifier; std::int64_t until; };
    std::mutex mutex_;
    std::map<std::string, Login> logins_;
    std::deque<std::string> order_;  // oldest first; may name logins that are already finished
};
}
