// Domain: task-modules
#include "actio/comment_events.hpp"

namespace actio {
std::size_t CommentEvents::subscribe(Subscriber subscriber) {
    auto entry = std::make_shared<const Entry>(std::move(subscriber));
    const std::lock_guard lock(mutex_);
    const auto id = ++next_;
    subscribers_.emplace(id, std::move(entry));
    return id;
}

void CommentEvents::unsubscribe(std::size_t id) {
    // Release the handler's captures after dropping the registry lock.
    decltype(subscribers_)::node_type removed;
    {
        const std::lock_guard lock(mutex_);
        removed = subscribers_.extract(id);
    }
}

void CommentEvents::created(const portus::Json& payload, const portus::Logger& log) const {
    std::vector<std::shared_ptr<const Entry>> snapshot;
    {
        const std::lock_guard lock(mutex_);
        for (const auto& entry : subscribers_) snapshot.push_back(entry.second);
    }
    if (snapshot.empty()) return;
    if (!dispatch_.submit([snapshot = std::move(snapshot), payload, log] {
        for (const auto& entry : snapshot) {
            try {
                entry->deliver("comments.created", payload, "comments");
            } catch (...) {
                log.warn("comments.created subscriber failed");
            }
        }
    })) log.warn("comments.created delivery queue is full");
}
}
