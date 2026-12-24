// Domain: realtime-channel
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <stdexcept>
#include "actio/websocket.hpp"
#include "group_commands.hpp"
#include "protocol.hpp"
#include "sessions.hpp"
#include "portus/ws.hpp"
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

struct EmptyPool final : portus::DbPool {
    struct Connection final : portus::DbConnection {
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}
        void execute(const portus::DbQuery&, portus::DbDeadline, portus::DbResult&) override {}
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(); }
};

// Commands over a real socket: what runs side by side, what keeps its order, and Node's refusals.
void checkCommands() {
    portus::LoopThread thread;
    auto& loop = thread.loop();
    const auto pool = std::make_shared<EmptyPool>();
    auto services = actio::makeServices(true, pool);

    std::mutex mutex;
    std::condition_variable changed;
    std::vector<Json> received;
    int blocked = 0;
    bool released = false;
    const auto block = [&](actio::Call&, const Json& payload) {
        std::unique_lock lock(mutex);
        ++blocked;
        changed.notify_all();
        changed.wait_for(lock, 10s, [&] { return released; });
        return payload;
    };
    std::vector<actio::WsCommand> commands;
    commands.push_back({"sample", "sync", "", block, 120s});
    commands.push_back({"sample", "slow", "", block});
    commands.push_back({"sample", "echo", "", [](actio::Call&, const Json& payload) { return payload; }});
    commands.push_back({"sample", "admin", "admin", [](actio::Call&, const Json& payload) { return payload; }});
    commands.push_back({"sample", "refuse", "", [](actio::Call&, const Json&) -> Json { throw actio::HttpReject(403, "Forbidden"); }});

    std::unique_ptr<actio::WebSocketService> service;
    std::unique_ptr<portus::HttpServer> server;
    std::shared_ptr<portus::WebSocket> socket;
    loop.dispatch_sync([&] {
        portus::HttpServerOptions options;
        service = std::make_unique<actio::WebSocketService>(loop, options, true, pool, services, std::move(commands));
        server = std::make_unique<portus::HttpServer>(loop, std::move(options));
        socket = portus::connect_websocket(loop, "ws://127.0.0.1:" + std::to_string(server->listen(0)) + "/ws");
        socket->on_message = [&](std::string_view frame, bool) {
            const std::lock_guard lock(mutex);
            received.push_back(Json::parse(frame));
            changed.notify_all();
        };
    });
    const auto until = [&](auto condition, const char* error) {
        std::unique_lock lock(mutex);
        require(changed.wait_for(lock, 5s, condition), error);
    };
    const auto request = [&](const char* module, const char* action, int n) {
        socket->send(Json::object({{"type", "module_request"}, {"module", module}, {"action", action},
                                   {"payload", Json::object({{"n", n}})}}).dump());
    };
    // One answer after `request`, which must be an error.
    const auto refused = [&](const char* module, const char* action, const char* code, const char* message) {
        std::size_t before = 0;
        {
            const std::lock_guard lock(mutex);
            before = received.size();
        }
        request(module, action, 0);
        until([&] { return received.size() > before; }, "no answer");
        const std::lock_guard lock(mutex);
        require(received.back() == Json::object({{"type", "error"}, {"code", code}, {"message", message},
            {"module", module}, {"action", action}}), message);
    };
    try {
        until([&] { return received.size() == 1; }, "no session");
        refused("sample", "unknown", "command_error", "Unknown action: sample.unknown");
        refused("other", "unknown", "command_error", "Unknown module: other");
        refused("group", "unknown", "command_error", "Unknown action: group.unknown");
        refused("sample", "admin", "forbidden", "Role \"admin\" required for sample.admin");
        refused("sample", "refuse", "command_error", "Forbidden");

        // Two long commands fill their own threads, and a waiting repeat of a short one blocks only itself.
        const std::size_t start = 6;  // the session and five refusals
        request("sample", "sync", 1);
        request("sample", "slow", 1);
        until([&] { return blocked == 2; }, "commands do not run side by side");
        request("sample", "slow", 2);
        request("sample", "echo", 1);
        request("sample", "echo", 2);
        until([&] { return received.size() == start + 2; }, "a long command held up a short one");
        {
            const std::lock_guard lock(mutex);
            require(received.at(start).at("payload").at("n") == Json(1) && received.at(start + 1).at("payload").at("n") == Json(2)
                && blocked == 2, "a repeated command overtook its predecessor");
            released = true;
            changed.notify_all();
        }
        until([&] { return received.size() == start + 5; }, "blocked commands were lost");
        const std::lock_guard lock(mutex);
        std::vector<Json> slow;
        for (const auto& message : received)
            if (message.at("action") == Json("slow")) slow.push_back(message.at("payload").at("n"));
        require(slow == std::vector<Json>{1, 2}, "answers of one command changed their order");
    } catch (...) {
        {
            const std::lock_guard lock(mutex);
            released = true;
            changed.notify_all();
        }
        // The callbacks use the locals above, so nothing may outlive this frame.
        server->close();
        loop.dispatch_sync([&] {
            server.reset();
            socket->terminate();
            service.reset();
        });
        throw;
    }
    server->close();
    loop.dispatch_sync([&] {
        server.reset();
        socket->terminate();
        socket.reset();
        service.reset();
    });
}
}

int main() try {
    checkUpgrade();
    checkSessions();
    checkCommands();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
