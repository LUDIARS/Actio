// Domain: service-runtime
#include "socket.hpp"
#include <stdexcept>

namespace actio::replay {
using portus::Json;

Socket::Socket(portus::EventLoop& loop, const std::string& url) {
    loop.dispatch_sync([&] {
        socket_ = portus::connect_websocket(loop, url);
        socket_->on_message = [state = state_](std::string_view text, bool) {
            auto message = Json::parse(text);
            const auto& type = message.at("type").as_string();
            if (type == "ping") return;
            const std::lock_guard lock(state->mutex);
            if (type == "notification") state->pushed.push_back(std::move(message));
            else state->answers.push_back(std::move(message));
            state->changed.notify_all();
        };
        socket_->on_close = [state = state_](int code, std::string_view reason) {
            const std::lock_guard lock(state->mutex);
            state->closed = Json::object({{"type", "closed"}, {"code", code}, {"reason", reason}});
            state->changed.notify_all();
        };
        socket_->on_error = [](const std::string&) {};
    });
    connected_ = next();
}

Socket::~Socket() { socket_->close(); }

Json Socket::next() {
    std::unique_lock lock(state_->mutex);
    if (!state_->changed.wait_for(lock, std::chrono::seconds(15), [&] { return !state_->answers.empty() || !state_->closed.is_null(); }))
        throw std::runtime_error("the WebSocket does not answer");
    if (state_->answers.empty()) return state_->closed;
    auto answer = std::move(state_->answers.front());
    state_->answers.pop_front();
    return answer;
}

Json Socket::ask(const Json& message) {
    socket_->send(message.dump());
    return next();
}

std::vector<Json> Socket::pushed() {
    const std::lock_guard lock(state_->mutex);
    return state_->pushed;
}
}
