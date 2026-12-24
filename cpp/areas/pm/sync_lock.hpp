// Domain: project-management
#pragma once
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace actio::pm {
// One synchronization per project inside this process. REST, WebSocket and the periodic job share one instance.
// Thread-safety: thread-safe
class SyncLock {
public:
    // Releases the project when destroyed.
    class Hold {
    public:
        Hold(SyncLock& owner, std::string project) : owner_(&owner), project_(std::move(project)) {}
        Hold(Hold&& other) noexcept : owner_(std::exchange(other.owner_, nullptr)), project_(std::move(other.project_)) {}
        Hold(const Hold&) = delete;
        Hold& operator=(const Hold&) = delete;
        Hold& operator=(Hold&&) = delete;
        ~Hold() { if (owner_) owner_->release(project_); }

    private:
        SyncLock* owner_;
        std::string project_;
    };

    bool running(std::string_view project) const {
        const std::lock_guard lock(mutex_);
        return projects_.contains(project);
    }
    // Empty when the project is already being synchronized.
    std::unique_ptr<Hold> tryAcquire(std::string_view project) {
        const std::lock_guard lock(mutex_);
        const auto [entry, inserted] = projects_.emplace(project);
        return inserted ? std::make_unique<Hold>(*this, *entry) : nullptr;
    }

private:
    void release(const std::string& project) {
        const std::lock_guard lock(mutex_);
        projects_.erase(project);
    }
    mutable std::mutex mutex_;
    std::set<std::string, std::less<>> projects_;
};
}
