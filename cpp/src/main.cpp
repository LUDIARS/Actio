// Domain: service-runtime
#include <charconv>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include "actio/app.hpp"
#include "actio/local_access.hpp"
#include "actio/log.hpp"
#include "actio/platform/settings.hpp"
#include "actio/postgres.hpp"
#include "actio/service_link.hpp"
#include "actio/websocket.hpp"
#include "lorica/byte_view.hpp"
#include "portus/env.hpp"
#include "portus/http.hpp"
#include "portus/stop_signal.hpp"
#include "portus/util.hpp"

#define ACTIO_STRINGIFY_IMPL(value) #value
#define ACTIO_STRINGIFY(value) ACTIO_STRINGIFY_IMPL(value)

namespace {
constexpr int drain_ms = 5000;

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

void declareIssueFields(actio::IssueFields& fields, const std::string& declarations) {
    if (declarations.empty()) return;
    const auto modules = portus::Json::parse(declarations, 32);
    if (!modules.is_object()) throw std::invalid_argument("ACTIO_ISSUE_CUSTOM_FIELDS must be an object");
    for (const auto& [module, definitions] : modules.members()) fields.replace(module, definitions);
}
}

int main() try {
    actio::setServiceLog(actio::openServiceLog());
    const std::string injected = portus::get_env("EXCUBITOR_SERVICE_VERSION");
    const auto trimmed = portus::trim(injected);
    std::string version(trimmed.empty() ? ACTIO_STRINGIFY(ACTIO_VERSION) : trimmed);
    auto services = actio::makeServices(false, {});
    // First, because every setting below may come from the stored layers as well as from the environment.
    actio::platform::installSettings(*services);
    const auto& setting = services->setting;
    const bool localMode = services->localMode = actio::readLocalMode(setting);
    // As in Node: links in notifications and the CORS origin come from it, so a missing one is not left for a user to find.
    if (setting("FRONTEND_URL").empty()) throw std::invalid_argument("FRONTEND_URL is required");
    if (const auto dialect = setting("DB_DIALECT"); !dialect.empty() && dialect != "postgres")
        throw std::invalid_argument("DB_DIALECT must be postgres");
    services->openPool = [](std::string url) -> std::shared_ptr<portus::DbPool> {
        return actio::makePostgresPool(std::move(url));
    };
    declareIssueFields(*services->fields, setting("ACTIO_ISSUE_CUSTOM_FIELDS"));
    const int port = listenPort(setting("ACTIO_PORT"));
    auto app = actio::assembleApp(std::move(version), services);

    // Before anything below starts a thread, because it replaces the shared fetch that jobs and WebSocket commands use.
    // The worker threads above this limit always stay free for everything else.
    const std::function<void()> endWaits = actio::limitOutbound(app, 48, 32);

    portus::EventLoop loop;
    std::optional<portus::HttpServer> server;
    // Destroyed after everything below has finished, because Windows ends the process once this is gone.
    portus::StopSignal stop(loop, [&loop, &server, &endWaits, services](portus::StopReason) {
        // Waits for other services end at once. What the database already holds still gets its answer, or people would
        // repeat a write that went through.
        services->stop();
        endWaits();
        if (!server) return loop.stop();
        server->drain(drain_ms, [&loop] { loop.stop(); });
    });
    // Runs after the server, the jobs and the WebSocket workers below are gone, so work they deferred still completes.
    const std::unique_ptr<actio::Services, decltype([](actio::Services* running) { running->finish(); })> finish(services.get());
    actio::WebSocketService websocket(loop, app.options, localMode,
        localMode ? services->pool : std::shared_ptr<portus::DbPool>{}, services, std::move(app.commands));
    // The same routes for other services, and Actio's own requests to them. Nothing opens without its key. Before the jobs
    // and the first deferred work, which hand delegations over through it.
    std::optional<actio::ServiceLink> link;
    if (const auto config = actio::readServiceLinkConfig(setting)) {
        link.emplace(*config, app.options, services->setting);
        services->delegations = link->delegations();
    }
    std::optional<actio::JobRunner> jobs;
    if (actio::backgroundJobsEnabled(services->setting)) jobs.emplace(loop, services, std::move(app.jobs));
    for (auto& start : app.starts) services->defer(std::move(start.name), start.timeout, std::move(start.run));
    // A handler that waits for another service holds its thread for seconds; Node has no such limit.
    app.options.worker_threads = 64;
    loop.set_timer(200, endWaits, true);
    // As in Node: a caller that hangs up cancels the request, so nothing is granted to somebody who cannot hear it.
    app.options.watch_client_close = true;
    // The caller's X-Request-Id names the request in every log line and answer, as in Node.
    app.options.accept_request_id = true;
    server.emplace(loop, std::move(app.options));
    server->listen(port, "127.0.0.1");
    actio::logInfo("[server] Actio server running on http://localhost:" + std::to_string(port));
    loop.run();
    server.reset();
    jobs.reset();
    link.reset();
    return 0;
} catch (const std::exception& error) {
    actio::logError(std::string("Actio startup failed: ") + error.what());
    return 1;
}
