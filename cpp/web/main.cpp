// actio-web: serves the built frontend on its own port and relays /api, /ws and /.well-known to actio_backend.
#include <cstdio>
#include <optional>
#include <stdexcept>
#include "server.hpp"
#include "portus/env.hpp"
#include "portus/stop_signal.hpp"

int main(int argc, char** argv) try {
    // <root>/bin/actio_web and a run from the repository root both find <root>/frontend/dist.
    std::error_code failed;
    auto root = std::filesystem::weakly_canonical(argc > 0 ? argv[0] : "", failed).parent_path().parent_path();
    if (failed || !std::filesystem::exists(root / "frontend" / "dist", failed)) root = std::filesystem::current_path();
    const auto config = actio::web::loadConfig([](const char* name) { return portus::get_env(name); }, root / "frontend" / "dist");
    if (!std::filesystem::is_regular_file(config.dist / "index.html", failed))
        throw std::runtime_error("index.html is missing; build the frontend first (cmake -P frontend/build.cmake)");

    portus::EventLoop loop;
    std::optional<actio::web::Server> server;
    portus::StopSignal stop(loop, [&](portus::StopReason) {
        if (!server) return loop.stop();
        server->drain(3000, [&loop] { loop.stop(); });
    });
    server.emplace(loop, config);
    const int port = server->listen();
    std::printf("[actio-web] serving the frontend on http://%s:%d -> http://%s:%d\n", config.host.c_str(), port,
        config.backendHost.c_str(), config.backendPort);
    std::fflush(stdout);
    loop.run();
    server.reset();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "actio-web startup failed: %s\n", error.what());
    return 1;
}
