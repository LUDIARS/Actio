#include <atomic>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include "routing.hpp"
#include "server.hpp"
#include "portus/http.hpp"
#include "portus/id.hpp"
#include "portus/socket.hpp"
#include "portus/ws.hpp"

namespace {
namespace fs = std::filesystem;
using namespace std::chrono_literals;

void require(bool condition, const char* error) {
    if (!condition) throw std::runtime_error(error);
}

void write(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

struct Dist {
    fs::path root = fs::temp_directory_path() / ("actio-web-" + portus::uuidv4());
    fs::path path = root / "dist";
    Dist() {
        write(root / "secret.txt", "secret");
        write(path / "index.html", "<title>main</title>");
        write(path / "declarative.html", "<title>declarative</title>");
        write(path / "assets" / "app-abc123.js", "console.log(1)");
        write(path / "assets" / "big-abc123.js", std::string(3'000'000, 'x'));
    }
    ~Dist() { std::error_code ignored; fs::remove_all(root, ignored); }
};

void checkStaticPaths(const Dist& dist) {
    using actio::web::resolveStaticPath;
    using actio::web::StaticResolution;
    const auto file = [&](std::string_view path) { return resolveStaticPath(dist.path, path); };
    require(file("/") == StaticResolution{dist.path / "index.html", false}, "root index differs");
    require(file("/assets/app-abc123.js")->file == dist.path / "assets/app-abc123.js", "asset not found");
    require(file("/declarative")->file == dist.path / "declarative.html"
        && file("/declarative.html")->file == dist.path / "declarative.html", "second page not found");
    require(file("/tasks/123") == StaticResolution{dist.path / "index.html", true}, "client route has no fallback");
    require(!file("/assets/missing.js"), "missing asset fell back");
    for (const std::string_view path : {"/../secret.txt", "/%2e%2e/secret.txt", "/%2e%2e%2fsecret.txt", "/..%5csecret.txt",
             "/%E0%A4%A", "/a%00b", "/assets/app-abc123.js%3a%3a%24DATA", "/nul", "/com1.txt", "/assets/app-abc123.js.", "x", ""})
        require(!file(path), "path outside the dist folder was accepted");
    require(actio::web::cacheControlOf(dist.path, dist.path / "assets/app-abc123.js").contains("immutable")
        && actio::web::cacheControlOf(dist.path, dist.path / "index.html") == "no-cache", "cache header differs");
    require(actio::web::contentTypeOf("a.HTML") == "text/html; charset=utf-8"
        && actio::web::contentTypeOf("a.bin") == "application/octet-stream", "content type differs");
}

void checkHosts() {
    using actio::web::isAllowedHost;
    for (const std::string_view host : {"localhost:17881", "127.0.0.1:17881", "[::1]:17881", "app.localhost", "192.168.0.2"})
        require(isAllowedHost(host, {}), "loopback or IP host refused");
    const std::vector<std::string> allowed{"actio.example.com"};
    require(isAllowedHost("actio.example.com", allowed) && isAllowedHost("Actio.Example.com:443", allowed), "public host refused");
    for (const std::string_view host : {"evil.example.com", "", "actio.example.com.evil.test", "127.0.0.1.evil.test", "1.2.3", "999.1.1.1", "[evil]"})
        require(!isAllowedHost(host, allowed), "unknown host accepted");
    using actio::web::isProxiedPath;
    for (const std::string_view path : {"/api/tasks", "/api", "/ws", "/.well-known/corpus.json"}) require(isProxiedPath(path), "backend path not relayed");
    for (const std::string_view path : {"/apidocs", "/tasks", "/", "/wsx"}) require(!isProxiedPath(path), "frontend path relayed");
}

actio::web::Config load(const std::map<std::string, std::string>& env) {
    return actio::web::loadConfig([&](const char* name) {
        const auto found = env.find(name);
        return found == env.end() ? std::string() : found->second;
    }, "frontend/dist");
}

void checkConfig() {
    const auto local = load({{"ACTIO_LOCAL_MODE", "1"}, {"ACTIO_WEB_PORT", "17881"}, {"ACTIO_URL", "http://127.0.0.1:17880"},
        {"ACTIO_CF_PUBLIC_ORIGIN", "https://actio.example.com"}, {"LUDIARS_ALLOWED_HOSTS", "a.example, b.example"}});
    require(local.host == "127.0.0.1" && local.port == 17881 && local.backendHost == "127.0.0.1" && local.backendPort == 17880
        && local.backendHostHeader.empty() && local.dist == fs::current_path() / "frontend" / "dist"
        && local.allowedHosts == std::vector<std::string>{"actio.example.com", "a.example", "b.example"}, "local settings differ");
    const auto open = load({{"FRONTEND_PORT", "5174"}, {"BACKEND_PORT", "3001"}});
    require(open.host == "0.0.0.0" && open.port == 5174 && open.backendHost == "localhost" && open.backendPort == 3001
        && open.backendHostHeader == "localhost:3001", "settings outside Excubitor differ");
    for (const std::map<std::string, std::string>& env : {std::map<std::string, std::string>{{"ACTIO_WEB_PORT", "x"}},
             {{"ACTIO_WEB_PORT", "70000"}}, {{"ACTIO_URL", "https://actio.test"}}, {{"ACTIO_URL", "nonsense"}}}) {
        bool refused = false;
        try { load(env); } catch (const std::invalid_argument&) { refused = true; }
        require(refused, "bad setting accepted");
    }
}

// Sends raw bytes and reads until `answers` complete answers arrived or the server closed.
struct Caller {
    portus::socket_t socket;
    explicit Caller(int port) : socket(portus::connect_tcp("127.0.0.1", port, 5000)) {}
    ~Caller() { portus::close_socket(socket); }

    void send(std::string_view text) const {
        while (!text.empty()) {
            const auto sent = portus::socket_send(socket, text.data(), text.size());
            if (sent > 0) text.remove_prefix(static_cast<std::size_t>(sent));
            else if (portus::last_error_would_block()) require(portus::wait_socket(socket, portus::kWrite, 5000) != 0, "send timed out");
            else throw std::runtime_error("connection closed while sending");
        }
    }
    std::string readToEnd() const {
        std::string all;
        char buffer[65536];
        for (;;) {
            require(portus::wait_socket(socket, portus::kRead, 10000) != 0, "answer timed out");
            const auto size = portus::socket_recv(socket, buffer, sizeof(buffer));
            if (size > 0) all.append(buffer, static_cast<std::size_t>(size));
            else if (size == 0 || !portus::last_error_would_block()) return all;
        }
    }
};

std::string get(int port, const std::string& target, const std::string& host = "127.0.0.1", const std::string& method = "GET",
                const std::string& more = "Connection: close\r\n") {
    const Caller caller(port);
    caller.send(method + " " + target + " HTTP/1.1\r\nHost: " + host + "\r\n" + more + "\r\n");
    return caller.readToEnd();
}

portus::HttpServerOptions backendOptions() {
    portus::HttpServerOptions options;
    options.routes = {
        {"GET", "/api/echo", [](portus::RequestContext& call) {
            return portus::json(portus::Json::object({{"target", call.target}, {"host", call.headers.get("host")},
                {"assertion", call.headers.get("cf-access-jwt-assertion")}, {"connection", call.headers.get("connection")}}));
        }},
        {"POST", "/api/echo", [](portus::RequestContext& call) {
            return portus::text(std::to_string(call.body.size()), 201, {{"set-cookie", "a=1"}, {"set-cookie", "b=2"}});
        }},
        {"GET", "/api/large", [](portus::RequestContext&) { return portus::text(std::string(40'000'000, 'y')); }},
    };
    options.websocket_upgrade.emplace();
    options.websocket_upgrade->authorize = [](const portus::RequestHead& request, std::string_view) -> std::optional<portus::Json> {
        if (request.target.contains("refuse")) return std::nullopt;
        return portus::Json(request.headers.get("host"));
    };
    options.websocket_upgrade->on_connection = [](const std::shared_ptr<portus::WebSocket>& socket, const portus::RequestHead&, const portus::Json& host) {
        const std::weak_ptr<portus::WebSocket> weak = socket;
        socket->on_message = [weak](std::string_view text, bool) { if (const auto self = weak.lock()) self->send("echo " + std::string(text)); };
        socket->send("host " + host.as_string());
    };
    return options;
}

struct Running {
    portus::LoopThread thread;
    std::unique_ptr<portus::HttpServer> backend;
    std::unique_ptr<actio::web::Server> web;
    int port = 0;
    int backendPort = 0;

    explicit Running(const Dist& dist, std::string hostHeader = {}) {
        thread.loop().dispatch_sync([&] {
            backend = std::make_unique<portus::HttpServer>(thread.loop(), backendOptions());
            backendPort = backend->listen(0);
            web = std::make_unique<actio::web::Server>(thread.loop(), actio::web::Config{
                "127.0.0.1", 0, dist.path, "localhost", backendPort, std::move(hostHeader), {"actio.example.com"}});
            port = web->listen();
        });
    }
    ~Running() {
        thread.loop().dispatch_sync([&] { web.reset(); });
        backend->close();
    }
};

void checkStaticAnswers(const Dist& dist) {
    const Running running(dist);
    const auto page = get(running.port, "/tasks/1?x=1");
    require(page.starts_with("HTTP/1.1 200 ") && page.ends_with("\r\n\r\n<title>main</title>")
        && page.contains("content-type: text/html; charset=utf-8\r\n") && page.contains("cache-control: no-cache\r\n"), "page differs");
    require(get(running.port, "/assets/none.js").starts_with("HTTP/1.1 404 "), "missing asset differs");
    const auto head = get(running.port, "/", "127.0.0.1", "HEAD");
    require(head.contains("content-length: 19\r\n") && head.ends_with("\r\n\r\n"), "HEAD differs");
    const auto post = get(running.port, "/", "127.0.0.1", "POST", "Content-Length: 5\r\n");
    require(post.starts_with("HTTP/1.1 405 ") && post.contains("allow: GET, HEAD\r\n"), "POST to a page differs");
    const auto blocked = get(running.port, "/", "evil.example.com");
    require(blocked.starts_with("HTTP/1.1 403 ") && blocked.ends_with("This host (\"evil.example.com\") is not allowed."), "unknown host answered");
    require(get(running.port, "/api/echo", "evil.example.com").starts_with("HTTP/1.1 403 "), "unknown host relayed");
    require(get(running.port, "/", "127.0.0.1\r\nHost: actio.example.com").starts_with("HTTP/1.1 403 "), "two hosts accepted");
    require(get(running.port, "bad target").starts_with("HTTP/1.1 400 "), "bad request differs");

    // Two requests on one connection, then a large file.
    const Caller caller(running.port);
    caller.send("GET / HTTP/1.1\r\nHost: localhost\r\n\r\nGET /assets/big-abc123.js HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    const auto both = caller.readToEnd();
    require(both.contains("<title>main</title>HTTP/1.1 200 ") && both.size() > 3'000'000 && both.ends_with("xxx"), "kept connection differs");
}

void checkRelay(const Dist& dist) {
    const Running running(dist);
    const auto echoed = get(running.port, "/api/echo?q=%20a", "actio.example.com", "GET", "Cf-Access-Jwt-Assertion: token\r\nConnection: keep-alive\r\n");
    require(echoed.contains(R"("target":"/api/echo?q=%20a","host":"actio.example.com","assertion":"token","connection":"close")"),
        "relayed request differs");
    const Caller poster(running.port);
    // The body arrives in pieces, partly before the backend is connected.
    poster.send("POST /api/echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 300000\r\n\r\n" + std::string(1000, 'z'));
    std::this_thread::sleep_for(20ms);
    poster.send(std::string(299'000, 'z'));
    const auto posted = poster.readToEnd();
    require(posted.starts_with("HTTP/1.1 201 ") && posted.contains("set-cookie: a=1\r\n") && posted.contains("set-cookie: b=2\r\n")
        && posted.ends_with("\r\n\r\n300000"), "relayed body differs");
    // More than the relay keeps in memory, for a caller that starts reading late.
    const Caller slow(running.port);
    slow.send("GET /api/large HTTP/1.1\r\nHost: localhost\r\n\r\n");
    std::this_thread::sleep_for(300ms);
    require(slow.readToEnd().size() > 40'000'000, "large answer was cut");

    const Running rewriting(dist, "backend.test");
    require(get(rewriting.port, "/api/echo").contains(R"("host":"backend.test")"), "host was not rewritten");
}

// Without index.html the backend builds the pages: files are served here and every other address is relayed.
void checkBackendPages(const Dist& dist) {
    fs::remove(dist.path / "index.html");
    Running running(dist);
    require(get(running.port, "/assets/app-abc123.js").starts_with("HTTP/1.1 200 "), "a file was not served");
    const auto page = [&](std::string_view path, std::string_view host = "localhost") { return get(running.port, std::string(path), std::string(host)); };
    require(page("/api/echo").starts_with("HTTP/1.1 200 "), "the API was not relayed");
    // The declarations of a screen come as one list, and a broken file is named.
    require(page("/ui/declarations.json").starts_with("HTTP/1.1 404 "), "declarations came from nowhere");
    write(dist.path / "ui" / "b.part.json", "{\"name\": \"b\"}\n");
    write(dist.path / "ui" / "a.app.json", "{\"name\":\"a\"}");
    write(dist.path / "ui" / "notes.txt", "x");
    const auto declared = page("/ui/declarations.json?x=1");
    require(declared.starts_with("HTTP/1.1 200 ") && declared.contains("cache-control: no-cache\r\n") && declared.ends_with(R"([{"name":"a"},{"name":"b"}])"), "the declarations differ");
    write(dist.path / "ui" / "b.part.json", "{");
    require(page("/ui/declarations.json").starts_with("HTTP/1.1 500 ") && page("/ui/declarations.json").contains(R"("file":"b.part.json")"), "a broken declaration is not named");
    require(page("/ui/declarations.json", "other.test").starts_with("HTTP/1.1 403 "), "another host read the declarations");
    running.backend->close();
    for (const char* path : {"/", "/tasks", "/tasks/a%2F1/detail", "/no-such.js", "/../secret"})
        require(page(path).starts_with("HTTP/1.1 502 "), "a page was not relayed");
    require(page("/tasks", "other.test").starts_with("HTTP/1.1 403 "), "another host reached the backend");
}

void checkUnreachable(const Dist& dist) {
    Running running(dist);
    running.backend->close();
    require(get(running.port, "/api/echo").starts_with("HTTP/1.1 502 "), "unreachable backend differs");
    require(get(running.port, "/").starts_with("HTTP/1.1 200 "), "page needs the backend");
}

void checkWebSocket(const Dist& dist) {
    Running running(dist);
    const auto url = "ws://127.0.0.1:" + std::to_string(running.port);
    std::mutex mutex;
    std::string log;
    const auto connect = [&](const std::string& path) {
        std::shared_ptr<portus::WebSocket> socket;
        running.thread.loop().dispatch_sync([&] {
            socket = portus::connect_websocket(running.thread.loop(), url + path);
            socket->on_message = [&](std::string_view text, bool) { const std::lock_guard lock(mutex); log += std::string(text) + ";"; };
            socket->on_close = [&](int code, std::string_view) { const std::lock_guard lock(mutex); log += "closed " + std::to_string(code) + ";"; };
        });
        return socket;
    };
    const auto wait = [&](std::string_view text) {
        for (int round = 0; round < 500; ++round) {
            { const std::lock_guard lock(mutex); if (log == text) return; }
            std::this_thread::sleep_for(10ms);
        }
        const std::lock_guard lock(mutex);
        throw std::runtime_error("WebSocket relay differs: " + log);
    };
    const auto socket = connect("/ws?token=1");
    const auto greeting = "host 127.0.0.1:" + std::to_string(running.port) + ";";
    wait(greeting);
    socket->send("one");
    wait(greeting + "echo one;");
    // Stopping the web server ends the socket at once instead of waiting for it.
    std::atomic<bool> drained = false;
    const auto began = std::chrono::steady_clock::now();
    running.thread.loop().dispatch_sync([&] { running.web->drain(3000, [&] { drained = true; }); });
    wait(greeting + "echo one;closed 1006;");
    while (!drained && std::chrono::steady_clock::now() - began < 2s) std::this_thread::sleep_for(5ms);
    require(drained, "drain waited for a WebSocket");
}

void checkRefusedUpgrade(const Dist& dist) {
    const Running running(dist);
    const std::string upgrade = "Connection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n";
    require(get(running.port, "/ws?refuse", "localhost", "GET", upgrade).starts_with("HTTP/1.1 403 "), "backend refusal was lost");
    require(get(running.port, "/tasks", "localhost", "GET", upgrade).starts_with("HTTP/1.1 403 "), "upgrade of a page accepted");
}
}

int main() try {
    const Dist dist;
    checkStaticPaths(dist);
    checkHosts();
    checkConfig();
    checkStaticAnswers(dist);
    checkRelay(dist);
    checkUnreachable(dist);
    checkWebSocket(dist);
    checkRefusedUpgrade(dist);
    checkBackendPages(dist);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
