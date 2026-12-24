// Domain: realtime-channel
#pragma once
#include <chrono>
#include <functional>
#include <map>
#include <vector>
#include "portus/json.hpp"

namespace actio {
// Accessed exclusively on the Portus event loop thread.
class WsSessions {
public:
    using Time = std::chrono::steady_clock::time_point;
    using Send = std::function<void(std::string_view)>;
    using Close = std::function<void()>;

    void add(std::string id, std::string user, Send send, Close close, Time now);
    void remove(std::string_view id);
    void pong(std::string_view id, Time now);
    void send(std::string_view id, const portus::Json& message) const;
    void broadcast(const std::vector<std::string>& users, const portus::Json& message) const;
    void heartbeat(Time now, std::int64_t epoch);

private:
    struct Session {
        std::string user;
        Send send;
        Close close;
        Time lastPong;
    };
    std::map<std::string, Session, std::less<>> sessions_;
};
}
