// Domain: realtime-channel
#include "sessions.hpp"
#include <algorithm>

namespace actio {
void WsSessions::add(std::string id, std::string user, Send send, Close close, Time now) {
    sessions_.emplace(std::move(id), Session{std::move(user), std::move(send), std::move(close), now});
}

void WsSessions::remove(std::string_view id) {
    // libstdc++ 13 lacks the C++23 heterogeneous erase, so look the entry up first.
    if (const auto found = sessions_.find(id); found != sessions_.end()) sessions_.erase(found);
}

void WsSessions::pong(std::string_view id, Time now) {
    if (const auto found = sessions_.find(id); found != sessions_.end()) found->second.lastPong = now;
}

void WsSessions::send(std::string_view id, const portus::Json& message) const {
    if (const auto found = sessions_.find(id); found != sessions_.end()) {
        // Portus can invoke on_close during a send when the send buffer overflows.
        const auto deliver = found->second.send;
        deliver(message.dump());
    }
}

void WsSessions::broadcast(const std::vector<std::string>& users, const portus::Json& message) const {
    std::vector<Send> recipients;
    for (const auto& [id, session] : sessions_) {
        if (std::ranges::find(users, session.user) != users.end()) recipients.push_back(session.send);
    }
    if (recipients.empty()) return;
    const auto frame = message.dump();
    for (const auto& deliver : recipients) deliver(frame);
}

void WsSessions::heartbeat(Time now, std::int64_t epoch) {
    constexpr auto pongTimeout = std::chrono::seconds(40);
    std::vector<Close> expired;
    std::vector<Send> active;
    for (auto it = sessions_.begin(); it != sessions_.end();) {
        if (now - it->second.lastPong > pongTimeout) {
            expired.push_back(std::move(it->second.close));
            it = sessions_.erase(it);
        } else {
            active.push_back(it->second.send);
            ++it;
        }
    }
    for (const auto& close : expired) close();
    if (active.empty()) return;
    const auto ping = portus::Json::object({{"type", "ping"}, {"ts", epoch}}).dump();
    for (const auto& deliver : active) deliver(ping);
}
}
