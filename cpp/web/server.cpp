#include "server.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>
#include "declarations.hpp"
#include "routing.hpp"
#include "portus/http_message.hpp"
#include "portus/json.hpp"
#include "portus/socket.hpp"
#include "portus/tcp_conn.hpp"

namespace actio::web {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr std::size_t max_head_bytes = 16 * 1024;
constexpr std::size_t max_connections = 1024;
constexpr std::size_t max_file_bytes = 64 * 1024 * 1024;
constexpr std::size_t no_limit = static_cast<std::size_t>(-1);
// A reader slower than its sender stops the sender here instead of filling memory. Answers get more room: the backend
// closes after each one, and Windows reports that close to a paused reader before the last bytes were read.
constexpr std::size_t max_waiting_request = 1024 * 1024;
constexpr std::size_t max_waiting_answer = 16 * 1024 * 1024;
constexpr auto head_timeout = 30s;
constexpr auto idle_timeout = 5s;
constexpr auto connect_timeout = 10s;
constexpr auto stalled_timeout = 30s;
constexpr auto linger_timeout = 2s;

enum class State {
    Head,       // waits for a request
    Connecting, // waits for the backend; what the caller sends meanwhile stays in `in`
    Relaying,   // both directions are raw bytes from here on
    Closing,    // everything is written; only the flush is left
};

struct Connection {
    std::shared_ptr<portus::TcpConn> client;
    std::shared_ptr<portus::TcpConn> backend;
    portus::socket_t pending = portus::kInvalidSocket;
    std::size_t nextAddress = 0;
    std::string in;
    State state = State::Head;
    Clock::time_point deadline;
    std::uint64_t sent = 0;
    bool upgraded = false; // a WebSocket, which has no end of its own to wait for
    bool answered = false; // the backend has sent something, so an error page would corrupt the answer
};

// The caller's connection carries one relayed request only. A second one would reach the backend unchecked.
std::string relayedHead(const portus::RequestHead& head, bool upgrade, const std::string& host) {
    std::string out = head.method + " " + head.target + " HTTP/1.1\r\n";
    for (const auto& [name, value] : head.headers.all()) {
        if (name == "keep-alive" || name == "proxy-connection" || (name == "connection" && !upgrade)) continue;
        out += name + ": " + (name == "host" && !host.empty() ? host : value) + "\r\n";
    }
    if (!upgrade) out += "connection: close\r\n";
    return out + "\r\n";
}

std::string answer(int status, const portus::HeaderList& headers, std::string_view body, bool keep, bool headOnly = false) {
    std::string out = "HTTP/1.1 " + std::to_string(status) + " " + portus::status_text(status) + "\r\n";
    for (const auto& [name, value] : headers) out += name + ": " + value + "\r\n";
    out += "content-length: " + std::to_string(body.size()) + "\r\nconnection: " + (keep ? "keep-alive" : "close") + "\r\n\r\n";
    if (!headOnly) out += body;
    return out;
}

const portus::HeaderList plain_text{{"content-type", "text/plain; charset=utf-8"}};

std::optional<std::string> readFile(const std::filesystem::path& path) {
    std::error_code failed;
    if (const auto size = std::filesystem::file_size(path, failed); failed || size > max_file_bytes) return std::nullopt;
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::string content{std::istreambuf_iterator<char>(file), {}};
    if (file.bad()) return std::nullopt;
    return content;
}
}

struct Server::Impl : std::enable_shared_from_this<Impl> {
    portus::EventLoop& loop;
    const Config config;
    std::vector<portus::SockAddr> addresses;
    portus::socket_t listener = portus::kInvalidSocket;
    std::set<std::shared_ptr<Connection>> connections;
    std::uint64_t sweepTimer = 0;
    std::uint64_t acceptTimer = 0;
    std::uint64_t drainTimer = 0;
    std::function<void()> drained;

    Impl(portus::EventLoop& loop_, Config config_) : loop(loop_), config(std::move(config_)) {
        portus::net_init();
        addresses = portus::resolve_tcp(config.backendHost, config.backendPort);
        if (addresses.empty()) throw std::runtime_error("Cannot resolve the Actio backend address");
    }

    int listen() {
        const auto opened = portus::listen_tcp(config.host, config.port);
        listener = opened.fd;
        watchListener();
        sweepTimer = loop.set_timer(1000, [this] { sweep(); }, true);
        return opened.port;
    }

    void watchListener() {
        loop.add(listener, portus::kRead, [this](unsigned) { accept(); });
    }

    void accept() {
        for (;;) {
            std::string peer;
            const auto socket = portus::accept_tcp(listener, &peer);
            if (socket == portus::kInvalidSocket) {
                if (portus::last_error_would_block()) return;
                // Out of descriptors, for example. Watching on would spin, because the caller still waits.
                loop.remove(listener);
                acceptTimer = loop.set_timer(100, [this] { acceptTimer = 0; watchListener(); });
                return;
            }
            if (connections.size() >= max_connections) {
                portus::close_socket(socket);
                continue;
            }
            open(socket);
        }
    }

    void open(portus::socket_t socket) {
        auto connection = std::make_shared<Connection>();
        connection->client = std::make_shared<portus::TcpConn>(loop, socket, no_limit);
        connection->deadline = Clock::now() + head_timeout;
        connections.insert(connection);
        const std::weak_ptr<Connection> weak = connection;
        connection->client->set_on_data([this, weak](const char* data, std::size_t size) {
            if (const auto self = weak.lock()) fromClient(self, data, size);
        });
        connection->client->set_on_close([this, weak] {
            if (const auto self = weak.lock()) forget(self);
        });
        connection->client->set_on_drain([weak] {
            if (const auto self = weak.lock(); self && self->backend) self->backend->pause_read(false);
        });
        connection->client->start();
    }

    void fromClient(const std::shared_ptr<Connection>& self, const char* data, std::size_t size) {
        if (self->state == State::Closing) return;
        if (self->state == State::Relaying) {
            self->backend->write(std::string(data, size));
            if (self->backend && self->backend->buffered() > max_waiting_request) self->client->pause_read(true);
            return;
        }
        if (self->state == State::Head && self->in.empty()) self->deadline = Clock::now() + head_timeout;
        self->in.append(data, size);
        if (self->state == State::Connecting) {
            if (self->in.size() > max_waiting_request) self->client->pause_read(true);
            return;
        }
        while (self->state == State::Head && !self->in.empty() && readRequest(self)) {}
    }

    // True once a whole request was answered and the next one may follow.
    bool readRequest(const std::shared_ptr<Connection>& self) {
        portus::RequestHead head;
        std::size_t consumed = 0;
        const auto parsed = portus::parse_request_head(self->in, max_head_bytes, head, consumed);
        if (parsed == portus::ParseResult::Incomplete) return false;
        if (parsed == portus::ParseResult::Bad) {
            finish(self, answer(400, plain_text, "Bad Request", false));
            return false;
        }
        const auto path = std::string_view(head.target).substr(0, head.target.find('?'));
        const bool upgrade = head.headers.find("upgrade") && portus::header_has_token(head.headers.get("connection"), "upgrade");
        const bool allowed = head.headers.count("host") == 1 && isAllowedHost(head.headers.get("host"), config.allowedHosts);
        // Screens the server builds itself have no index.html, so an address without a file is the backend's to answer.
        const bool screens = !resolveStaticPath(config.dist, "/");
        const auto resolved = screens && path == "/" ? std::nullopt : resolveStaticPath(config.dist, path);
        const bool declared = path == declarations_path && !upgrade;
        if (allowed && !declared && (isProxiedPath(path) || (screens && !upgrade && !resolved))) {
            self->in.replace(0, consumed, relayedHead(head, upgrade, config.backendHostHeader));
            self->state = State::Connecting;
            self->upgraded = upgrade;
            self->deadline = Clock::now() + connect_timeout;
            connect(self);
            return false;
        }
        if (!allowed) {
            finish(self, answer(403, plain_text, "Blocked request. This host ("
                + portus::Json(head.headers.get("host")).dump() + ") is not allowed.", false));
            return false;
        }
        if (upgrade) {
            finish(self, answer(403, plain_text, "Forbidden", false));
            return false;
        }
        const bool headOnly = head.method == "HEAD";
        if (head.method != "GET" && !headOnly) {
            finish(self, answer(405, {{"allow", "GET, HEAD"}}, "", false));
            return false;
        }
        std::uint64_t length = 0;
        const bool body = !portus::parse_content_length(head.headers, length) || length > 0 || head.headers.find("transfer-encoding");
        const bool keep = !body && head.minor_version >= 1 && !drained
            && !portus::header_has_token(head.headers.get("connection"), "close");
        self->in.erase(0, consumed);
        const auto content = resolved ? readFile(resolved->file) : std::nullopt;
        const auto declarations = declared ? std::optional(readDeclarations(config.dist / "ui")) : std::nullopt;
        std::string reply = declarations
            ? answer(declarations->status, {{"content-type", "application/json; charset=utf-8"}, {"cache-control", "no-cache"}}, declarations->body, keep, headOnly)
            : content
            ? answer(200, {{"content-type", std::string(contentTypeOf(resolved->file))},
                {"cache-control", std::string(cacheControlOf(config.dist, resolved->file))}}, *content, keep, headOnly)
            : answer(404, plain_text, "Not Found", keep, headOnly);
        if (!keep) {
            finish(self, reply);
            return false;
        }
        self->client->write(reply);
        self->deadline = Clock::now() + idle_timeout;
        return !self->client->closed();
    }

    // Tries the backend's addresses in turn; "localhost" can name both ::1 and 127.0.0.1.
    void connect(const std::shared_ptr<Connection>& self) {
        while (self->nextAddress < addresses.size()) {
            bool waiting = false;
            const auto socket = portus::start_connect(addresses[self->nextAddress++], &waiting);
            if (socket == portus::kInvalidSocket) continue;
            if (!waiting) return relay(self, socket);
            self->pending = socket;
            loop.add(socket, portus::kWrite, [this, self](unsigned) {
                const auto ready = self->pending;
                loop.remove(ready);
                self->pending = portus::kInvalidSocket;
                if (portus::socket_error(ready) == 0) return relay(self, ready);
                portus::close_socket(ready);
                connect(self);
            });
            return;
        }
        std::fprintf(stderr, "[actio-web] cannot reach the backend at %s:%d\n", config.backendHost.c_str(), config.backendPort);
        finish(self, answer(502, plain_text, "Bad Gateway", false));
    }

    void relay(const std::shared_ptr<Connection>& self, portus::socket_t socket) {
        portus::set_nodelay(socket);
        self->backend = std::make_shared<portus::TcpConn>(loop, socket, no_limit);
        self->state = State::Relaying;
        const std::weak_ptr<Connection> weak = self;
        self->backend->set_on_data([weak](const char* data, std::size_t size) {
            const auto connection = weak.lock();
            if (!connection) return;
            connection->answered = true;
            connection->client->write(std::string(data, size));
            if (connection->backend && connection->client->buffered() > max_waiting_answer) connection->backend->pause_read(true);
        });
        self->backend->set_on_close([this, weak] {
            const auto connection = weak.lock();
            if (!connection || connection->state != State::Relaying) return;
            finish(connection, connection->answered ? "" : answer(502, plain_text, "Bad Gateway", false));
        });
        self->backend->set_on_drain([weak] {
            if (const auto connection = weak.lock()) connection->client->pause_read(false);
        });
        self->backend->start();
        const auto waiting = std::exchange(self->in, {});
        self->backend->write(waiting);
        if (self->state == State::Relaying && self->backend->buffered() <= max_waiting_request) self->client->pause_read(false);
    }

    // Ends the backend's side. The state goes first, because closing the backend calls back into this connection.
    void release(const std::shared_ptr<Connection>& self) {
        self->state = State::Closing;
        if (self->pending != portus::kInvalidSocket) {
            loop.remove(self->pending);
            portus::close_socket(std::exchange(self->pending, portus::kInvalidSocket));
        }
        if (self->backend) self->backend->close();
    }

    // Writes the last bytes and closes after they are gone.
    void finish(const std::shared_ptr<Connection>& self, const std::string& last) {
        release(self);
        self->in.clear();
        self->sent = self->client->sent_bytes();
        self->deadline = Clock::now() + (self->client->buffered() + last.size() > 0 ? Clock::duration(stalled_timeout) : linger_timeout);
        self->client->write(last);
        self->client->end();
    }

    void forget(const std::shared_ptr<Connection>& self) {
        release(self);
        connections.erase(self);
        if (drained && connections.empty()) complete();
    }

    void sweep() {
        const auto now = Clock::now();
        for (const auto& self : std::vector(connections.begin(), connections.end())) {
            // Raw bytes flow for as long as both sides want: a WebSocket stays open for days.
            if (self->state == State::Relaying) continue;
            if (self->state == State::Closing && self->client->buffered() > 0 && self->client->sent_bytes() != self->sent) {
                self->sent = self->client->sent_bytes();
                self->deadline = now + stalled_timeout;
            } else if (self->state == State::Closing && self->client->buffered() == 0) {
                self->deadline = std::min(self->deadline, now + linger_timeout);
            }
            if (now < self->deadline) continue;
            if (self->state == State::Connecting) finish(self, answer(502, plain_text, "Bad Gateway", false));
            else self->client->close();
        }
    }

    void stopListening() {
        if (acceptTimer) loop.cancel_timer(std::exchange(acceptTimer, 0));
        else if (listener != portus::kInvalidSocket) loop.remove(listener);
        if (listener != portus::kInvalidSocket) portus::close_socket(std::exchange(listener, portus::kInvalidSocket));
    }

    void drain(int timeoutMs, std::function<void()> done) {
        stopListening();
        drained = std::move(done);
        drainTimer = loop.set_timer(timeoutMs, [this] {
            drainTimer = 0;
            for (const auto& self : std::vector(connections.begin(), connections.end())) self->client->close();
        });
        for (const auto& self : std::vector(connections.begin(), connections.end())) {
            if (self->state == State::Head || self->upgraded) self->client->close();
        }
        if (drained && connections.empty()) complete();
    }

    void complete() {
        if (drainTimer) loop.cancel_timer(std::exchange(drainTimer, 0));
        // After the current callback, so the caller may destroy this server.
        loop.post(std::exchange(drained, nullptr));
    }

    void shutdown() {
        drained = nullptr;
        stopListening();
        if (sweepTimer) loop.cancel_timer(std::exchange(sweepTimer, 0));
        if (drainTimer) loop.cancel_timer(std::exchange(drainTimer, 0));
        for (const auto& self : std::vector(connections.begin(), connections.end())) self->client->close();
    }
};

Server::Server(portus::EventLoop& loop, Config config) : impl_(std::make_shared<Impl>(loop, std::move(config))) {}
Server::~Server() { impl_->shutdown(); }
int Server::listen() { return impl_->listen(); }
void Server::drain(int timeoutMs, std::function<void()> done) { impl_->drain(timeoutMs, std::move(done)); }

}
