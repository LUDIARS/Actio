// Domain: realtime-channel
#pragma once
#include "actio/area.hpp"
#include "portus/db.hpp"
#include "portus/http.hpp"
#include "portus/thread_pool.hpp"

namespace actio {
// Owns the workers and subscription registry. The HTTP server must be destroyed
// before this object, and the event loop must outlive both.
class WebSocketService {
public:
    WebSocketService(portus::EventLoop& loop, portus::HttpServerOptions& options,
                     bool localMode, std::shared_ptr<portus::DbPool> pool,
                     std::shared_ptr<Services> services = {}, std::vector<WsCommand> commands = {});
    ~WebSocketService();

    WebSocketService(const WebSocketService&) = delete;
    WebSocketService& operator=(const WebSocketService&) = delete;

private:
    struct Impl;
    std::unique_ptr<portus::ThreadPool> worker_;
    // Commands that may outlast the others, such as a sync, so they never hold up the short ones.
    std::unique_ptr<portus::ThreadPool> longWorker_;
    std::shared_ptr<Impl> impl_;
};
}
