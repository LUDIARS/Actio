#include <cstdio>
#include <stdexcept>
#include "actio/websocket.hpp"
#include "group_commands.hpp"
#include "protocol.hpp"
#include "sessions.hpp"
#include "upgrade.hpp"

namespace {
using portus::Json;
using namespace std::chrono_literals;

void require(bool condition, const char* error) {
    if (!condition) throw std::runtime_error(error);
}

void checkUpgrade() {
    portus::EventLoop loop;
    portus::HttpServerOptions options;
    actio::WebSocketService service(loop, options, true, {});
    require(options.websocket_upgrade && options.websocket_upgrade->path == "/ws", "missing shared upgrade");
    const auto& authorize = options.websocket_upgrade->authorize;
    portus::RequestHead request{"GET", "/ws", 1, {}};
    request.headers.add("Host", "localhost:17880");
    request.headers.add("Origin", "http://localhost:17880");
    request.headers.add("Sec-Fetch-Site", "same-origin");
    const auto user = authorize(request, "127.0.0.1");
    require(user && user->at("id") == "actio-local", "loopback owner rejected");
    const auto first = actio::connectedMessage("first", *user);
    const auto reauthorized = authorize(request, "127.0.0.1");
    require(reauthorized.has_value(), "reconnect was rejected");
    const auto second = actio::connectedMessage("second", *reauthorized);
    require(first.at("type") == "connected" && first.at("session_id") != second.at("session_id")
        && first.at("user") == second.at("user") && first.at("user").members().size() == 3, "connected frame differs");
    require(!authorize(request, "192.0.2.1") && !actio::authorizeWebSocket(false, request, "127.0.0.1"),
        "non-local upgrade accepted");
    request.headers.add("X-Forwarded-For", "127.0.0.1");
    require(!authorize(request, "127.0.0.1"), "proxy upgrade accepted");
    portus::RequestHead foreign{"GET", "/ws", 1, {}};
    foreign.headers.add("Host", "localhost:17880");
    foreign.headers.add("Origin", "https://example.test");
    require(!authorize(foreign, "127.0.0.1"), "foreign origin accepted");
}

void checkSessions() {
    actio::WsSessions sessions;
    const actio::WsSessions::Time start{};
    const auto users = actio::groupPushRecipients({"actor", "peer", "peer", ""}, "actor");
    require(users == std::vector<std::string>{"peer"}, "recipient set differs");
    std::vector<Json> messages;
    unsigned closed = 0;
    const auto send = [&](std::string_view frame) { messages.push_back(Json::parse(frame)); };
    const auto unrelated = [](std::string_view) { require(false, "notification leaked"); };
    sessions.add("original", "peer", send, [&] { ++closed; sessions.remove("original"); }, start);
    sessions.add("other-tab", "peer", send, [&] { ++closed; }, start);
    sessions.add("actor-tab", "actor", unrelated, [] {}, start);
    sessions.add("unrelated-tab", "unrelated", unrelated, [] {}, start);
    const auto notification = actio::wsNotification("group.event_created", Json::object(), 0);
    sessions.broadcast(users, notification);
    require(messages == std::vector<Json>{notification, notification}, "missed subscribed tab");

    sessions.remove("actor-tab");
    sessions.remove("unrelated-tab");
    sessions.pong("other-tab", start + 30s);
    sessions.heartbeat(start + 60s, 60'000);
    require(closed == 1 && messages.size() == 3 && messages.back().at("type") == "ping", "heartbeat differs");
    sessions.add("reconnected", "peer", send, [] {}, start + 60s);
    sessions.send("original", actio::wsError("command_error", "late reply"));
    sessions.broadcast(users, notification);
    require(messages.size() == 5 && messages.at(3) == notification && messages.at(4) == notification,
        "reconnected session failed to subscribe");
}
}

int main() try {
    checkUpgrade();
    checkSessions();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
