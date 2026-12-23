#include "actio/app.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include "actio/concordia_routes.hpp"
#include "actio/external_routes.hpp"
#include "actio/liveness.hpp"
#include "actio/public_issues.hpp"
#include "actio/timetable.hpp"
#include "portus/util.hpp"

namespace actio {
namespace {
// One digit per segment: 0 literal, 1 parameter, 2 rest. The erased form spots two rows for one address.
std::pair<std::string, std::string> shape(const portus::RouteDef& route) {
    std::string rank, erased = route.method + ' ';
    for (std::size_t start = 0; start < route.path.size();) {
        auto end = route.path.find('/', start + 1);
        if (end == std::string::npos) end = route.path.size();
        const auto segment = std::string_view(route.path).substr(start, end - start);
        const bool parameter = segment.starts_with("/{");
        const bool rest = parameter && segment.ends_with(":*}");
        rank += !parameter ? '0' : rest ? '2' : '1';
        erased += rest ? "/{*}" : parameter ? "/{}" : std::string(segment);
        start = end;
    }
    return {rank, erased};
}

// Routes migrated before cpp/areas existed. Their files keep their owners listed in the design document.
void addMigratedRoutes(portus::HttpServerOptions& options, const std::string& version, Services& services,
                       PmFetch pm) {
    options.routes.emplace_back("GET", "/api/health/live", [version](portus::RequestContext&) {
        return portus::json(liveStatus(version, portus::now_ms()));
    });
    auto pool = services.pool;
    addPublicIssueRoutes(options, pool, makeConcordiaPublicGet(services.setting("CONCORDIA_URL")));
    addConcordiaReadRoutes(options, services.localMode, pool, services.fields, services.comments);
    // Outside local mode these routes stay closed, so they get no pool.
    if (!services.localMode) pool.reset();
    addExternalScheduleRoutes(options, pool);
    addTimetableRoute(options);
    addPmOperationRoutes(options, services.localMode, std::move(pm));
}
}

void orderRoutes(std::vector<portus::RouteDef>& routes) {
    std::set<std::string> seen;
    std::vector<std::pair<std::string, portus::RouteDef>> ranked;
    ranked.reserve(routes.size());
    for (auto& route : routes) {
        auto [rank, erased] = shape(route);
        if (!seen.insert(erased).second)
            throw std::invalid_argument("two routes claim " + route.method + ' ' + route.path);
        ranked.emplace_back(std::move(rank), std::move(route));
    }
    std::ranges::stable_sort(ranked, {}, [](const auto& entry) -> const std::string& { return entry.first; });
    routes.clear();
    for (auto& [rank, route] : ranked) routes.push_back(std::move(route));
}

App assembleApp(std::string version, std::shared_ptr<Services> services, PmFetch pm,
                const std::vector<AreaEntry>& areas) {
    App app;
    app.services = std::move(services);
    app.options.allowed_hosts = {"localhost", "127.0.0.1", "[::1]"};
    // Areas may replace services, so they register before the older routes read them.
    Area area(app.services);
    for (const auto& entry : areas) entry.add(area);
    if (auto& target = *app.services; !target.pool && target.openPool) {
        if (auto url = target.setting("DATABASE_URL"); !url.empty()) target.pool = target.openPool(std::move(url));
    }
    addMigratedRoutes(app.options, version, *app.services, std::move(pm));
    for (auto& route : area.routes) app.options.routes.push_back(std::move(route));
    orderRoutes(app.options.routes);

    std::ranges::stable_sort(area.middlewares, {}, [](const auto& entry) { return entry.first; });
    for (auto& [order, middleware] : area.middlewares) app.options.middlewares.push_back(std::move(middleware));
    for (const auto& change : area.changes) change(app.options);

    std::set<std::pair<std::string, std::string>> commands;
    for (const auto& command : area.commands) {
        if (!commands.emplace(command.module, command.action).second)
            throw std::invalid_argument("two areas claim WebSocket command " + command.module + '.' + command.action);
    }
    app.commands = std::move(area.commands);
    app.jobs = std::move(area.jobs);
    return app;
}
}
