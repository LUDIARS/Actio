#include <charconv>
#include <cstdio>
#include <optional>
#include <span>
#include <stdexcept>
#include "actio/app.hpp"
#include "actio/local_access.hpp"
#include "actio/postgres.hpp"
#include "actio/websocket.hpp"
#include "lorica/byte_view.hpp"
#include "portus/env.hpp"
#include "portus/http.hpp"
#include "portus/stop_signal.hpp"
#include "portus/util.hpp"

#define ACTIO_STRINGIFY_IMPL(value) #value
#define ACTIO_STRINGIFY(value) ACTIO_STRINGIFY_IMPL(value)

namespace {
int listenPort(const std::string& value) {
    const auto view = std::as_bytes(std::span(value.data(), value.size()));
    const auto bytes = lorica::byte_view::make(view.data(), view.size(), 5);
    if (bytes) {
        int port = 0;
        const char* end = value.data() + bytes->size();
        const auto parsed = std::from_chars(value.data(), end, port);
        if (parsed.ec == std::errc{} && parsed.ptr == end && port >= 1 && port <= 65535)
            return port;
    }
    throw std::invalid_argument("ACTIO_PORT must be a port between 1 and 65535");
}

void declareIssueFields(actio::IssueFields& fields) {
    const auto declarations = portus::get_env("ACTIO_ISSUE_CUSTOM_FIELDS");
    if (declarations.empty()) return;
    const auto modules = portus::Json::parse(declarations, 32);
    if (!modules.is_object()) throw std::invalid_argument("ACTIO_ISSUE_CUSTOM_FIELDS must be an object");
    for (const auto& [module, definitions] : modules.members()) fields.replace(module, definitions);
}
}

int main() try {
    const std::string injected = portus::get_env("EXCUBITOR_SERVICE_VERSION");
    const auto trimmed = portus::trim(injected);
    std::string version(trimmed.empty() ? ACTIO_STRINGIFY(ACTIO_PACKAGE_VERSION) : trimmed);
    const bool localMode = actio::readLocalMode();
    auto services = actio::makeServices(localMode, {});
    services->openPool = [](std::string url) -> std::shared_ptr<portus::DbPool> {
        return actio::makePostgresPool(std::move(url));
    };
    declareIssueFields(*services->fields);
    const int port = listenPort(portus::get_env("ACTIO_PORT"));
    auto app = actio::assembleApp(std::move(version), services, localMode
        ? actio::makePmNodeTransport(portus::get_env("ACTIO_PM_NODE_PORT"), port) : actio::PmFetch{});

    portus::EventLoop loop;
    // Destroyed after everything below has finished, because Windows ends the process once this is gone.
    portus::StopSignal stop(loop, [&loop, services](portus::StopReason) {
        services->stop();
        loop.stop();
    });
    actio::WebSocketService websocket(loop, app.options, localMode,
        localMode ? services->pool : std::shared_ptr<portus::DbPool>{}, services, std::move(app.commands));
    std::optional<actio::JobRunner> jobs;
    if (actio::backgroundJobsEnabled(services->setting)) jobs.emplace(loop, services, std::move(app.jobs));
    portus::HttpServer server(loop, std::move(app.options));
    server.listen(port, "127.0.0.1");
    loop.run();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "Actio startup failed: %s\n", error.what());
    return 1;
}
