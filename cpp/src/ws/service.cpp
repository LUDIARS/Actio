#include "actio/websocket.hpp"
#include "actio/local_owner.hpp"
#include "group_commands.hpp"
#include "portus/id.hpp"
#include "portus/thread_pool.hpp"
#include "portus/util.hpp"
#include "protocol.hpp"
#include "sessions.hpp"
#include "upgrade.hpp"
#include "write_body.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;
using portus::WebSocket;
using Clock = std::chrono::steady_clock;
constexpr auto commandTimeout = std::chrono::seconds(8);
constexpr auto pingIntervalMs = 30'000;
constexpr std::size_t queuedCommands = 64;
}

struct WebSocketService::Impl : std::enable_shared_from_this<WebSocketService::Impl> {
    portus::EventLoop& loop;
    const std::shared_ptr<portus::DbPool> pool;
    WsSessions sessions;
    std::uint64_t heartbeatTimer = 0;
    portus::ThreadPool& worker;

    Impl(portus::EventLoop& loop, std::shared_ptr<portus::DbPool> pool, portus::ThreadPool& worker)
        : loop(loop), pool(std::move(pool)), worker(worker) {}

    ~Impl() {
        if (heartbeatTimer) loop.cancel_timer(heartbeatTimer);
    }

    void attach(const std::shared_ptr<WebSocket>& socket, const Json& user) {
        if (!pool) {
            socket->close(1011, "Local identity unavailable");
            return;
        }
        const std::weak_ptr<WebSocket> weak = socket;
        const auto deadline = Clock::now() + commandTimeout;
        if (!worker.submit([this, weak, user, deadline] {
            bool ready = false;
            if (!weak.expired() && Clock::now() < deadline) {
                try {
                    auto connection = pool->acquire(deadline);
                    provisionLocalOwner(*connection, deadline);
                    ready = true;
                } catch (const std::exception&) {
                    // Refuse the session if its local identity could not be provisioned.
                }
            }
            loop.post([service = weak_from_this(), weak, user, ready] {
                const auto state = service.lock();
                if (!state) return;
                if (const auto ws = weak.lock(); ws && ws->ready_state() == WebSocket::OPEN) {
                    if (ready) state->registerSession(ws, user);
                    else ws->close(1011, "Local identity unavailable");
                }
            });
        })) socket->close(1011, "Server busy");
    }

    void registerSession(const std::shared_ptr<WebSocket>& socket, const Json& user) {
        const auto id = portus::uuidv4();
        const std::weak_ptr<WebSocket> weak = socket;
        sessions.add(id, user.at("id").as_string(),
            [weak](std::string_view message) { if (const auto ws = weak.lock()) ws->send(message); },
            [weak] { if (const auto ws = weak.lock()) ws->close(); },
            Clock::now());
        socket->on_close = [service = weak_from_this(), id](int, std::string_view) {
            if (const auto state = service.lock()) state->sessions.remove(id);
        };
        socket->on_message = [service = weak_from_this(), id](std::string_view frame, bool) {
            if (const auto state = service.lock()) state->receive(id, frame);
        };
        sessions.send(id, connectedMessage(id, user));
    }

    void receive(const std::string& id, std::string_view frame) {
        Json message;
        try {
            message = parseWriteBody(frame);
        } catch (const WriteError&) {
            sessions.send(id, wsError("parse_error", "Invalid JSON"));
            return;
        }
        const auto& type = message.at("type").as_string();
        if (type == "pong") {
            sessions.pong(id, Clock::now());
        } else if (type == "module_request") {
            dispatch(id, message);
        } else {
            sessions.send(id, wsError("unknown_message_type", "Unknown message type"));
        }
    }

    void dispatch(const std::string& id, const Json& message) {
        const auto& module = message.at("module").as_string();
        const auto& action = message.at("action").as_string();
        if (module.empty() || action.empty()) {
            sessions.send(id, wsError("invalid_request", "module and action are required"));
            return;
        }
        if (module != "group" || !isGroupScheduleCommand(action)) {
            sessions.send(id, wsError("command_error", "Unknown command"));
            return;
        }
        const auto deadline = Clock::now() + commandTimeout;
        if (!worker.submit([this, id, action, payload = message.at("payload"), deadline] {
            execute(id, action, payload, deadline);
        })) sessions.send(id, wsError("command_error", "Server busy"));
    }

    void execute(const std::string& id, const std::string& action, const Json& payload,
                 portus::DbDeadline deadline) {
        GroupCommandResult result;
        Json response;
        try {
            if (Clock::now() >= deadline) throw portus::DbTimeout("Command expired in queue");
            auto connection = pool->acquire(deadline);
            result = runLocalGroupCommand(*connection, deadline, action, payload);
            response = wsResponse("group", action, std::move(result.response));
        } catch (const WriteError& error) {
            response = wsError("command_error", error.what());
        } catch (const std::exception&) {
            response = wsError("command_error", "Database operation failed");
        }
        loop.post([service = weak_from_this(), id, response = std::move(response), result = std::move(result)] {
            // Notify even if the caller disconnected after submitting the committed command.
            if (const auto state = service.lock()) {
                state->sessions.broadcast(result.recipients, result.notification);
                state->sessions.send(id, response);
            }
        });
    }
};

WebSocketService::WebSocketService(portus::EventLoop& loop, portus::HttpServerOptions& options,
                                   bool localMode, std::shared_ptr<portus::DbPool> pool)
    // Serial replies preserve the browser's FIFO matching for the same command.
    : worker_(std::make_unique<portus::ThreadPool>(1, queuedCommands)),
      impl_(std::make_shared<Impl>(loop, std::move(pool), *worker_)) {
    auto& upgrade = options.websocket_upgrade.emplace();
    upgrade.authorize = [localMode](const auto& request, auto peer) {
        return authorizeWebSocket(localMode, request, peer);
    };
    upgrade.on_connection = [service = std::weak_ptr<Impl>(impl_)](const auto& socket, const auto&, const auto& user) {
        if (const auto state = service.lock()) state->attach(socket, user);
    };
    if (localMode) {
        impl_->heartbeatTimer = loop.set_timer(pingIntervalMs, [service = std::weak_ptr<Impl>(impl_)] {
            if (const auto state = service.lock()) state->sessions.heartbeat(Clock::now(), portus::now_ms());
        }, true);
    }
}

WebSocketService::~WebSocketService() {
    worker_.reset();
}
}
