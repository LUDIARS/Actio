// Domain: identity-access
#pragma once
#include <map>
#include <mutex>
#include <string>
#include "actio/area.hpp"

namespace actio::access {
// Cernere's published Ed25519 keys, kept in memory. A key stays valid until the process ends, as in Node.
// Thread-safety: thread-safe
class PasetoKeys {
public:
    // Download the keys. A failure keeps the ones already held.
    void refresh(const Fetch& fetch, const std::string& cernereUrl);
    // Refresh when no key is held yet, at most every 30 seconds. Covers a process whose periodic work is off.
    void ensure(const Fetch& fetch, const std::string& cernereUrl, std::int64_t nowMs);
    // Claims of a user_for_project token that one of the keys signed for the audience, or null.
    portus::Json verify(std::string_view token, std::string_view audience, std::int64_t nowMs) const;

private:
    mutable std::mutex mutex_;
    std::map<std::string, std::string> keys_;
    std::mutex refreshMutex_;
    std::int64_t lastAttempt_ = 0;
};
}
