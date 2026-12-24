// Domain: identity-access
#pragma once
#include <chrono>
#include <mutex>
#include <optional>
#include <unordered_map>
#include "actio/area.hpp"

namespace actio::access {
// Names, addresses and roles of recently seen users, in memory only and for one hour like Node's Redis cache.
// Thread-safety: thread-safe
class SessionCache {
public:
    using Clock = std::chrono::steady_clock;
    std::optional<UserDirectory::User> find(const std::string& id, Clock::time_point now = Clock::now()) const;
    void save(UserDirectory::User user, Clock::time_point now = Clock::now());
    void forget(const std::string& id);
    // The cached user while its role still matches the token's, otherwise the token's user, which is then cached.
    UserDirectory::User reconcile(UserDirectory::User fromToken, Clock::time_point now = Clock::now());

private:
    struct Entry { UserDirectory::User user; Clock::time_point expires; };
    mutable std::mutex mutex_;
    std::unordered_map<std::string, Entry> entries_;
};
}
