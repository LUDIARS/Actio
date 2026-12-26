// Domain: identity-access
#include "cernere_client.hpp"
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include "portus/event_loop.hpp"
#include "portus/util.hpp"
#include "portus/ws.hpp"

namespace actio::access {
namespace {
using portus::Json;
using portus::WebSocket;
using Clock = std::chrono::steady_clock;
// Login, connection and request follow each other, so together they stay within 8 seconds.
constexpr int loginTimeoutMs = 2'000;
constexpr auto connectTimeout = std::chrono::seconds(2);
constexpr auto requestTimeout = std::chrono::seconds(4);
// Callers share one failed attempt for this long, so a page of names does not wait for each user in turn.
constexpr auto retryDelay = std::chrono::seconds(5);
constexpr std::size_t maxFrameBytes = 16 * 1024 * 1024;

// The answers of one request() call. Guarded by Link::mutex.
struct Batch {
    std::vector<CernereGateway::Answer> answers;
    std::size_t open = 0;
};

// State the socket callbacks reach on the loop thread.
struct Link {
    std::mutex mutex;
    std::condition_variable changed;
    std::shared_ptr<WebSocket> socket;  // set while open
    std::map<std::string, std::pair<std::shared_ptr<Batch>, std::size_t>> pending;
    bool connecting = false;
    std::string failure;                // why the last attempt failed; empty after a success
    Clock::time_point failedAt;
    std::uint64_t nextId = 0;

    // The caller holds the mutex.
    void settle(const std::string& id, CernereGateway::Answer answer) {
        const auto found = pending.find(id);
        if (found == pending.end()) return;
        auto& [batch, index] = found->second;
        batch->answers[index] = std::move(answer);
        --batch->open;
        pending.erase(found);
        changed.notify_all();
    }

    void receive(std::string_view frame) {
        Json message;
        try {
            message = Json::parse(frame);
        } catch (const portus::JsonError&) {
            return;
        }
        const auto& id = message.at("request_id").as_string();
        if (id.empty() || message.at("type") == Json("ping")) return;
        const std::lock_guard lock(mutex);
        if (message.at("type") == Json("module_response")) return settle(id, {message.at("payload"), std::nullopt});
        const auto& code = message.at("code");
        const auto& text = message.at("message");
        settle(id, {{}, text.is_string() ? text.as_string()
                                         : "Cernere error: " + (code.is_string() ? code.as_string() : "unknown")});
    }

    void lost(const WebSocket* closed) {
        const std::lock_guard lock(mutex);
        if (socket.get() != closed) return;
        socket.reset();
        while (!pending.empty()) settle(std::string(pending.begin()->first), {{}, "WS closed"});
    }
};

// The outcome of opening one socket.
struct Opening {
    std::mutex mutex;
    std::condition_variable changed;
    std::optional<std::string> error;  // empty text once open

    void finish(std::string text) {
        const std::lock_guard lock(mutex);
        if (!error) error = std::move(text);
        changed.notify_all();
    }
};

class CernereClient final : public CernereGateway {
public:
    explicit CernereClient(std::weak_ptr<Services> services) : services_(std::move(services)) {}
    ~CernereClient() override {
        std::shared_ptr<WebSocket> socket;
        {
            const std::lock_guard lock(link_->mutex);
            socket = link_->socket;
        }
        if (socket) thread_->loop().dispatch_sync([&] { socket->terminate(); });
    }

    std::vector<Answer> request(std::string_view module, std::string_view action, std::vector<Json> payloads) override {
        const auto batch = std::make_shared<Batch>();
        batch->answers.resize(payloads.size());
        try {
            const auto socket = connect();
            submit(batch, socket, module, action, std::move(payloads));
        } catch (const std::exception& error) {
            for (auto& answer : batch->answers) answer = {{}, error.what()};
        }
        return std::move(batch->answers);
    }

private:
    void submit(const std::shared_ptr<Batch>& batch, const std::shared_ptr<WebSocket>& socket,
                std::string_view module, std::string_view action, std::vector<Json> payloads) {
        std::vector<std::string> ids, frames;
        std::unique_lock lock(link_->mutex);
        if (link_->socket != socket) throw CernereError("Cernere WS is not connected");
        for (std::size_t i = 0; i < payloads.size(); ++i) {
            const auto& id = ids.emplace_back("req_" + std::to_string(portus::now_ms()) + '_' + std::to_string(link_->nextId++));
            link_->pending.emplace(id, std::pair(batch, i));
            ++batch->open;
            frames.push_back(Json::object({{"type", "module_request"}, {"request_id", id}, {"module", module},
                                           {"action", action}, {"payload", std::move(payloads[i])}}).dump());
        }
        lock.unlock();
        for (const auto& frame : frames) socket->send(frame);
        lock.lock();
        link_->changed.wait_for(lock, requestTimeout, [&] { return batch->open == 0; });
        const auto late = "Cernere request timeout: " + std::string(module) + '.' + std::string(action);
        for (const auto& id : ids) link_->settle(id, {{}, late});
    }

    // The open socket, opening it when needed. One thread connects; the others wait for its outcome.
    std::shared_ptr<WebSocket> connect() {
        std::unique_lock lock(link_->mutex);
        link_->changed.wait(lock, [&] { return !link_->connecting; });
        if (link_->socket) return link_->socket;
        if (!link_->failure.empty() && Clock::now() - link_->failedAt < retryDelay) throw CernereError(link_->failure);
        link_->connecting = true;
        lock.unlock();
        std::shared_ptr<WebSocket> socket;
        std::string failure;
        try {
            socket = open();
        } catch (const std::exception& error) {
            failure = error.what();
        }
        lock.lock();
        link_->connecting = false;
        link_->failure = failure;
        link_->failedAt = Clock::now();
        link_->changed.notify_all();
        if (failure.empty() && link_->socket != socket) failure = "Cernere WS is not connected";
        if (!failure.empty()) throw CernereError(failure);
        return socket;
    }

    std::shared_ptr<WebSocket> open() {
        const auto services = services_.lock();
        if (!services) throw CernereError("Cernere WS is not connected");
        const auto base = services->setting("CERNERE_URL");
        const auto token = projectToken(*services, base);
        const auto url = (base.starts_with("http") ? "ws" + base.substr(4) : base)
            + "/ws/project?token=" + portus::percent_encode_component(token);
        if (!thread_) thread_ = std::make_unique<portus::LoopThread>();
        portus::WebSocketClientOptions options;
        options.max_payload = maxFrameBytes;
        const auto opening = std::make_shared<Opening>();
        std::shared_ptr<WebSocket> socket;
        std::string refused;
        thread_->loop().dispatch_sync([&] {
            try {
                socket = portus::connect_websocket(thread_->loop(), url, options);
                watch(socket, opening);
            } catch (const std::exception& error) {
                refused = error.what();  // an address this client cannot use, such as wss://
            }
        });
        if (!refused.empty()) throw CernereError(refused);
        std::unique_lock lock(opening->mutex);
        if (!opening->changed.wait_for(lock, connectTimeout, [&] { return opening->error.has_value(); })) {
            lock.unlock();
            socket->terminate();
            throw CernereError("Cernere project WS connect timeout");
        }
        if (!opening->error->empty()) throw CernereError(*opening->error);
        return socket;
    }

    void watch(const std::shared_ptr<WebSocket>& socket, const std::shared_ptr<Opening>& opening) {
        const std::weak_ptr<WebSocket> weak = socket;
        socket->on_open = [link = link_, opening, weak] {
            {
                const std::lock_guard lock(link->mutex);
                link->socket = weak.lock();
            }
            opening->finish("");
        };
        socket->on_message = [link = link_](std::string_view frame, bool) { link->receive(frame); };
        socket->on_close = [link = link_, opening, raw = socket.get()](int code, std::string_view) {
            opening->finish("WS closed before open: code=" + std::to_string(code));
            link->lost(raw);
        };
    }

    const std::weak_ptr<Services> services_;
    const std::shared_ptr<Link> link_ = std::make_shared<Link>();
    // Last member: its destruction ends the loop before the link goes away.
    std::unique_ptr<portus::LoopThread> thread_;
};
}

// Node's client_credentials login, answered with a project token.
std::string projectToken(Services& services, const std::string& base) {
    const auto id = services.setting("CERNERE_PROJECT_CLIENT_ID");
    const auto secret = services.setting("CERNERE_PROJECT_CLIENT_SECRET");
    if (base.empty() || id.empty() || secret.empty())
        throw CernereError("Cernere project credentials not configured (CERNERE_URL / CERNERE_PROJECT_CLIENT_ID / "
                           "CERNERE_PROJECT_CLIENT_SECRET)");
    portus::FetchRequest request;
    request.method = "POST";
    request.headers = {{"Accept", "*/*"}, {"Content-Type", "application/json"}};
    request.body = Json::object({{"grant_type", "project_credentials"}, {"client_id", id},
                                 {"client_secret", secret}}).dump();
    request.timeout_ms = loginTimeoutMs;
    portus::FetchResponse response;
    try {
        response = services.fetch(base + "/api/auth/login", request);
    } catch (const portus::FetchError&) {
        throw CernereError("fetch failed");
    }
    if (!response.ok())
        throw CernereError("Cernere project login failed: " + std::to_string(response.status) + ' ' + response.body);
    std::string token;
    try {
        token = Json::parse(response.body).at("accessToken").as_string();
    } catch (const portus::JsonError&) {
        // Reported below: a login without a token is no login.
    }
    if (token.empty()) throw CernereError("Cernere project login returned no token");
    return token;
}

std::shared_ptr<CernereGateway> makeCernereClient(std::weak_ptr<Services> services) {
    return std::make_shared<CernereClient>(std::move(services));
}
}
