// Domain: realtime-channel
#include "actio/websocket.hpp"
#include <deque>
#include <map>
#include <set>
#include "actio/access/group_activity.hpp"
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
constexpr int retryMs = 50;
constexpr std::size_t shortThreads = 4;
constexpr std::size_t longThreads = 2;
// Repeats of one command that one session may have waiting.
constexpr std::size_t queuedRepeats = 16;

// Node's isAnonymous: a session whose token names nobody may connect but runs no command.
bool namesNobody(std::string_view user) {
    const auto name = portus::to_lower(portus::trim(user));
    return name.empty() || name == "anonymous" || name == "unknown";
}

// Node's roleSatisfies: administrators pass every gate, and a group role includes the lower ones.
bool roleSatisfies(std::string_view required, std::string_view actual) {
    if (actual == "admin" || actual == "system_admin" || actual == required) return true;
    const auto rank = [](std::string_view role) {
        return role == "group_member" ? 1 : role == "group_leader" ? 2 : role == "group_owner" ? 3 : 0;
    };
    return rank(required) > 0 && rank(actual) >= rank(required);
}
}

struct WebSocketService::Impl : std::enable_shared_from_this<WebSocketService::Impl> {
    portus::EventLoop& loop;
    const std::shared_ptr<portus::DbPool> pool;
    const std::shared_ptr<Services> services;
    // Null in tests that run without services; then only the direct loopback owner may connect.
    const std::shared_ptr<access::AccessIdentity> identity;
    // Commands registered by cpp/areas, keyed by "module.action".
    std::map<std::string, WsCommand, std::less<>> commands;
    WsSessions sessions;
    // The profile each session was admitted with. Event loop thread only, like sessions.
    std::map<std::string, Json, std::less<>> users;
    std::uint64_t heartbeatTimer = 0;
    portus::ThreadPool& worker;
    portus::ThreadPool& longWorker;
    // Work that has to wait for an earlier run of the same command in the same session. Different commands run
    // side by side, as in Node, while the browser can match the answers of one command by their order.
    struct Lane {
        portus::ThreadPool& threads;
        std::deque<std::function<void()>> waiting;  // the first one is running
    };
    // Event loop thread only.
    std::map<std::string, Lane, std::less<>> lanes;
    std::set<std::string, std::less<>> modules{"group"};

    Impl(portus::EventLoop& loop, std::shared_ptr<portus::DbPool> pool, portus::ThreadPool& worker,
         portus::ThreadPool& longWorker,
         std::shared_ptr<Services> services, std::vector<WsCommand> registered)
        : loop(loop), pool(std::move(pool)), services(std::move(services)),
          identity(this->services ? std::dynamic_pointer_cast<access::AccessIdentity>(this->services->identity) : nullptr),
          worker(worker), longWorker(longWorker) {
        for (auto& command : registered) {
            modules.insert(command.module);
            auto key = command.module + '.' + command.action;
            commands.emplace(std::move(key), std::move(command));
        }
    }

    ~Impl() {
        if (heartbeatTimer) loop.cancel_timer(heartbeatTimer);
    }

    // Runs on the event loop with the answer of the upgrade (see upgrade.hpp).
    void attach(const std::shared_ptr<WebSocket>& socket, const Json& user) {
        if (const auto& refusal = user.at("refuse").as_string(); !refusal.empty()) {
            const auto& message = user.at("message").as_string();
            socket->send(wsError(refusal, message).dump());
            socket->close(1008, message);
        } else if (user.find("assertion")) {
            confirm(socket, user.at("assertion").as_string());
        } else if (user.at("localMode") == Json(true)) {
            attachOwner(socket, user);
        } else {
            registerSession(socket, user);
        }
    }

    // Verify a Cloudflare Access assertion whose key still has to be downloaded.
    void confirm(const std::shared_ptr<WebSocket>& socket, const std::string& assertion) {
        const std::weak_ptr<WebSocket> weak = socket;
        if (!worker.submit([this, weak, assertion] {
            const auto owner = identity->confirmOwner(assertion);
            loop.post([service = weak_from_this(), weak, owner] {
                const auto state = service.lock();
                const auto ws = weak.lock();
                if (!state || !ws || ws->ready_state() != WebSocket::OPEN) return;
                if (owner.anonymous()) ws->close(1008, "local_access_required");
                else state->attachOwner(ws, sessionProfile(owner));
            });
        })) socket->close(1011, "Server busy");
    }

    void attachOwner(const std::shared_ptr<WebSocket>& socket, const Json& user) {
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
        users.insert_or_assign(id, user);
        const std::weak_ptr<WebSocket> weak = socket;
        sessions.add(id, user.at("id").as_string(),
            [weak](std::string_view message) { if (const auto ws = weak.lock()) ws->send(message); },
            [weak] { if (const auto ws = weak.lock()) ws->close(); },
            Clock::now());
        socket->on_close = [service = weak_from_this(), id](int, std::string_view) {
            if (const auto state = service.lock()) {
                state->sessions.remove(id);
                state->users.erase(id);
            }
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
            sessions.send(id, wsError("unknown_message_type", "Unknown type: " + (type.empty() ? "undefined" : type)));
        }
    }

    // Queue work behind earlier runs with the same key. False when too much is waiting already.
    bool enqueue(const std::string& key, portus::ThreadPool& threads, std::function<void()> work) {
        const auto [lane, idle] = lanes.try_emplace(key, Lane{threads, {}});
        if (lane->second.waiting.size() >= queuedRepeats) return false;
        lane->second.waiting.push_back(std::move(work));
        if (!idle || start(key, lane->second)) return true;
        lanes.erase(lane);
        return false;
    }

    bool start(const std::string& key, const Lane& lane) {
        return lane.threads.submit([this, key, work = lane.waiting.front()] {
            work();
            loop.post([service = weak_from_this(), key] {
                if (const auto state = service.lock()) state->advance(key);
            });
        });
    }

    void advance(const std::string& key) {
        const auto lane = lanes.find(key);
        lane->second.waiting.pop_front();
        if (lane->second.waiting.empty()) lanes.erase(lane);
        else resume(key);
    }

    void resume(const std::string& key) {
        if (start(key, lanes.at(key))) return;
        // The threads have no room. Their own work ends soon, so ask again instead of dropping accepted work.
        loop.set_timer(retryMs, [service = weak_from_this(), key] {
            if (const auto state = service.lock()) state->resume(key);
        });
    }

    void dispatch(const std::string& id, const Json& message) {
        const auto& module = message.at("module").as_string();
        const auto& action = message.at("action").as_string();
        if (module.empty() || action.empty()) {
            sessions.send(id, wsError("invalid_request", "module and action are required"));
            return;
        }
        const auto name = module + '.' + action;
        const auto found = commands.find(name);
        const bool migratedGroup = found == commands.end() && module == "group" && isGroupScheduleCommand(action);
        if (found == commands.end() && !migratedGroup) {
            sessions.send(id, wsError("command_error",
                modules.contains(module) ? "Unknown action: " + name : "Unknown module: " + module, module, action));
            return;
        }
        const auto user = users.at(id);
        if (namesNobody(user.at("id").as_string())) {
            sessions.send(id, wsError("auth_required", "Authentication required for " + name, module, action));
            return;
        }
        bool accepted = false;
        if (migratedGroup) {
            // These commands act as the local owner and know no other caller.
            if (user.at("localMode") != Json(true)) {
                sessions.send(id, wsError("command_error", "This command serves only the local owner for now", module, action));
                return;
            }
            accepted = enqueue(id + ' ' + name, worker, [this, id, action, payload = message.at("payload")] {
                execute(id, action, payload, Clock::now() + commandTimeout);
            });
        } else {
            const auto& command = found->second;
            if (!command.role.empty() && !roleSatisfies(command.role, user.at("role").as_string())) {
                sessions.send(id, wsError("forbidden", "Role \"" + command.role + "\" required for " + name, module, action));
                return;
            }
            accepted = enqueue(id + ' ' + name, command.timeout > commandTimeout ? longWorker : worker,
                [this, id, user, &command, payload = message.at("payload")] {
                    execute(id, user, command, payload, Clock::now() + command.timeout);
                });
        }
        if (!accepted) sessions.send(id, wsError("command_error", "Server busy", module, action));
    }

    void execute(const std::string& id, const Json& user, const WsCommand& command, const Json& payload,
                 portus::DbDeadline deadline) {
        Json response;
        try {
            Call call(*services, sessionPrincipal(user), deadline);
            response = wsResponse(command.module, command.action, command.run(call, payload));
        } catch (const WriteError& error) {
            response = wsError("command_error", error.what(), command.module, command.action);
        } catch (const HttpReject& rejected) {
            response = wsError("command_error", rejected.body.at("error").as_string(), command.module, command.action);
        } catch (const std::exception&) {
            response = wsError("command_error", "Database operation failed", command.module, command.action);
        }
        loop.post([service = weak_from_this(), id, response = std::move(response)] {
            if (const auto state = service.lock()) state->sessions.send(id, response);
        });
    }

    void execute(const std::string& id, const std::string& action, const Json& payload,
                 portus::DbDeadline deadline) {
        GroupCommandResult result;
        Json response;
        try {
            auto connection = pool->acquire(deadline);
            const auto name = localOwnerProfile().at("name").as_string();
            result = runGroupCommand(*connection, deadline, local_owner_id, name, action, payload);
            if (services) access::logGroupEntry(*services->activity, local_owner_id, name, result.response);
            response = wsResponse("group", action, std::move(result.response));
        } catch (const WriteError& error) {
            response = wsError("command_error", error.what(), "group", action);
        } catch (const std::exception&) {
            response = wsError("command_error", "Database operation failed", "group", action);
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
                                   bool localMode, std::shared_ptr<portus::DbPool> pool,
                                   std::shared_ptr<Services> services, std::vector<WsCommand> commands)
    : worker_(std::make_unique<portus::ThreadPool>(shortThreads, queuedCommands)),
      longWorker_(std::make_unique<portus::ThreadPool>(longThreads, queuedCommands)),
      impl_(std::make_shared<Impl>(loop, std::move(pool), *worker_, *longWorker_, std::move(services), std::move(commands))) {
    if (impl_->services) {
        impl_->services->push->connect([service = std::weak_ptr<Impl>(impl_)](std::vector<std::string> users, Json message) {
            if (const auto state = service.lock()) {
                state->loop.post([service, users = std::move(users), message = std::move(message)] {
                    if (const auto target = service.lock()) target->sessions.broadcast(users, message);
                });
            }
        });
    }
    auto& upgrade = options.websocket_upgrade.emplace();
    upgrade.authorize = [localMode, identity = impl_->identity](const auto& request, auto peer) {
        return identity ? admitWebSocket(*identity, request, peer) : authorizeWebSocket(localMode, request, peer);
    };
    upgrade.on_connection = [service = std::weak_ptr<Impl>(impl_)](const auto& socket, const auto&, const auto& user) {
        if (const auto state = service.lock()) state->attach(socket, user);
    };
    if (localMode || impl_->identity) {
        impl_->heartbeatTimer = loop.set_timer(pingIntervalMs, [service = std::weak_ptr<Impl>(impl_)] {
            if (const auto state = service.lock()) state->sessions.heartbeat(Clock::now(), portus::now_ms());
        }, true);
    }
}

WebSocketService::~WebSocketService() {
    if (impl_->services) impl_->services->push->connect({});
    // Join both before the state their work uses goes away.
    worker_.reset();
    longWorker_.reset();
}
}
