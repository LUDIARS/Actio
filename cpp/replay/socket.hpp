// Domain: service-runtime
#pragma once
// A browser's WebSocket: one command at a time, with the notices that arrive in between kept apart.
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "portus/json.hpp"
#include "portus/ws.hpp"

namespace actio::replay {
// The callbacks run on the event loop and share only State, under its mutex. One caller at a time.
// Thread-safety: thread-compatible
class Socket {
public:
    // Returns after the first message. A refused connection "answers" {type: "closed", code, reason} to everything.
    Socket(portus::EventLoop& loop, const std::string& url);
    ~Socket();
    const portus::Json& connected() const { return connected_; }
    portus::Json ask(const portus::Json& message);
    std::vector<portus::Json> pushed();

private:
    // Shared with the callbacks, which may still run while this object ends.
    struct State {
        std::mutex mutex;
        std::condition_variable changed;
        std::deque<portus::Json> answers;
        std::vector<portus::Json> pushed;
        portus::Json closed;
    };
    portus::Json next();
    std::shared_ptr<State> state_ = std::make_shared<State>();
    std::shared_ptr<portus::WebSocket> socket_;
    portus::Json connected_;
};
}
