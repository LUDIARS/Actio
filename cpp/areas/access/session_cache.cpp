// Domain: identity-access
#include "session_cache.hpp"

namespace actio::access {
namespace {
constexpr auto lifetime = std::chrono::hours(1);
constexpr std::size_t capacity = 10'000;
}

std::optional<UserDirectory::User> SessionCache::find(const std::string& id, Clock::time_point now) const {
    const std::lock_guard lock(mutex_);
    const auto found = entries_.find(id);
    if (found == entries_.end() || found->second.expires <= now) return std::nullopt;
    return found->second.user;
}

void SessionCache::save(UserDirectory::User user, Clock::time_point now) {
    const std::lock_guard lock(mutex_);
    if (entries_.size() >= capacity) std::erase_if(entries_, [&](const auto& entry) { return entry.second.expires <= now; });
    if (entries_.size() >= capacity) entries_.clear();
    auto id = user.id;
    entries_.insert_or_assign(std::move(id), Entry{std::move(user), now + lifetime});
}

void SessionCache::forget(const std::string& id) {
    const std::lock_guard lock(mutex_);
    entries_.erase(id);
}

UserDirectory::User SessionCache::reconcile(UserDirectory::User fromToken, Clock::time_point now) {
    if (auto cached = find(fromToken.id, now); cached && cached->role == fromToken.role) return *cached;
    save(fromToken, now);
    return fromToken;
}
}
