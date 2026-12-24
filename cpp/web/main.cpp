// Domain: web-frontend
// actio-web: serves the built frontend on its own port and relays /api, /ws and /.well-known to actio_backend.
#include <cstdio>
#include <optional>
#include <stdexcept>
#include "server.hpp"
#include "portus/env.hpp"
#include "portus/stop_signal.hpp"

int main(int argc, char** argv) try {
    // An installed actio_web has the files beside it. One from a build folder runs from the repository root.
    std::error_code failed;
    auto files = std::filesystem::weakly_canonical(argc > 0 ? argv[0] : "", failed).parent_path() / "public";
    if (failed || !std::filesystem::exists(files, failed)) files = std::filesystem::current_path() / "cpp" / "web" / "public";
    const auto config = actio::web::loadConfig([](const char* name) { return portus::get_env(name); }, files);
    if (!std::filesystem::is_regular_file(config.dist / "ui.css", failed))
        throw std::runtime_error("ui.css is missing; ACTIO_WEB_DIST_DIR must name cpp/web/public");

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
