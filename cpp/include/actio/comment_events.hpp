// Domain: task-modules
#pragma once
#include <cstddef>
#include <functional>
#include <map>
#include <mutex>
#include "portus/log.hpp"
#include "portus/thread_pool.hpp"

namespace actio {
// Thread-safety: thread-safe
class CommentEvents {
public:
    using Subscriber = std::function<void(std::string_view topic, const portus::Json& payload,
                                          std::string_view source)>;
    std::size_t subscribe(Subscriber subscriber);
    void unsubscribe(std::size_t id);
    void created(const portus::Json& payload, const portus::Logger& log) const;

private:
    struct Entry {
        explicit Entry(Subscriber callback) : deliver(std::move(callback)) {}
        Subscriber deliver;
    };

    mutable std::mutex mutex_;
    std::size_t next_ = 0;
    std::map<std::size_t, std::shared_ptr<const Entry>> subscribers_;
    mutable portus::ThreadPool dispatch_{1, 128};
};
}
