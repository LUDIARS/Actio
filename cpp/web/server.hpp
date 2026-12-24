// Domain: web-frontend
#pragma once
#include <functional>
#include <memory>
#include "config.hpp"
#include "portus/event_loop.hpp"

namespace actio::web {

// Serves the built frontend and passes /api, /ws and /.well-known through to the backend byte for byte.
// Everything runs on the loop's thread. Destroy it before the loop.
class Server {
public:
    Server(portus::EventLoop& loop, Config config);
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    int listen(); // the bound port, useful when the configured one is 0
    // Stops accepting, lets running answers finish for up to `timeoutMs`, then closes everything and calls `done`.
    void drain(int timeoutMs, std::function<void()> done);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}
