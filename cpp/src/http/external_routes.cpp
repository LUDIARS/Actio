// Domain: external-modules
#include "actio/external_routes.hpp"
#include <chrono>
#include <optional>
#include <string>
#include "api_client_auth.hpp"
#include "external_calendar.hpp"
#include "external_reminders.hpp"
#include "external_schedules.hpp"
#include "write_body.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;
using portus::DbConnection;
using portus::DbDeadline;
using Request = portus::RequestContext;
constexpr auto request_timeout = std::chrono::seconds(8);

portus::Reply privateJson(const Json& body, int status = 200) {
    return portus::json(body, status, {{"Cache-Control", "no-store"}});
}

portus::Reply error(std::string_view message, int status) {
    return privateJson(Json::object({{"error", message}}), status);
}

// The body is parsed before the lease, but a parse failure answers only after the key is accepted,
// because Node's requireApiKey runs before the route reads the body.
struct Body {
    Json value;
    std::optional<WriteError> invalid;
    const Json& get() const {
        if (invalid) throw *invalid;
        return value;
    }
};

Body readBody(const Request& request) {
    Body body;
    try {
        body.value = parseWriteBody(request.body);
    } catch (const WriteError& rejected) {
        body.invalid.emplace(rejected);
    }
    return body;
}

struct ExternalRoutes {
    std::shared_ptr<portus::DbPool> pool;

    // Authenticate the key for one scope, then run the operation for the key's user on the same lease.
    template<class Operation>
    portus::Reply serve(const Request& request, std::string_view scope, Operation operation) {
        const auto credentials = readApiCredentials(request.headers);
        if (!credentials) return privateJson(missingCredentialsBody(), 401);
        if (!pool) return error("Database unavailable", 503);
        try {
            const auto deadline = std::chrono::steady_clock::now() + request_timeout;
            auto connection = pool->acquire(deadline);
            const auto user = authenticateApiClient(*connection, deadline, *credentials, scope);
            return operation(*connection, deadline, std::string_view(user));
        } catch (const ApiAuthError& rejected) {
            return privateJson(rejected.body, rejected.status);
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        } catch (const portus::DbTimeout&) {
            return error("Database unavailable", 503);
        } catch (const portus::DbDisconnected&) {
            return error("Database unavailable", 503);
        }
    }
};

void addCalendarRoutes(portus::HttpServerOptions& options, const std::shared_ptr<ExternalRoutes>& routes) {
    const std::string base = "/api/external/calendar/events";
    options.routes.emplace_back("GET", base, [routes](Request& request) {
        return routes->serve(request, "calendar", [](DbConnection& connection, DbDeadline deadline,
                                                     std::string_view user) {
            return privateJson(listCalendarEvents(connection, deadline, user));
        });
    });
    options.routes.emplace_back("GET", base + "/{id}", [routes](Request& request) {
        return routes->serve(request, "calendar", [&](DbConnection& connection, DbDeadline deadline,
                                                      std::string_view user) {
            const auto& id = request.params.at("id").as_string();
            return privateJson(Json::object({{"event", readCalendarEvent(connection, deadline, user, id)}}));
        });
    });
    options.routes.emplace_back("POST", base, [routes](Request& request) {
        const auto body = readBody(request);
        return routes->serve(request, "calendar", [&](DbConnection& connection, DbDeadline deadline,
                                                      std::string_view user) {
            return privateJson(Json::object({{"event", createCalendarEvent(connection, deadline, user, body.get())}}),
                               201);
        });
    });
    options.routes.emplace_back("PUT", base + "/{id}", [routes](Request& request) {
        const auto body = readBody(request);
        return routes->serve(request, "calendar", [&](DbConnection& connection, DbDeadline deadline,
                                                      std::string_view user) {
            // Node answers 404 for a foreign or missing event before it reads the body.
            const auto& id = request.params.at("id").as_string();
            requireCalendarEvent(connection, deadline, user, id);
            return privateJson(Json::object({{"event", updateCalendarEvent(connection, deadline, user, id,
                                                                            body.get())}}));
        });
    });
    options.routes.emplace_back("DELETE", base + "/{id}", [routes](Request& request) {
        return routes->serve(request, "calendar", [&](DbConnection& connection, DbDeadline deadline,
                                                      std::string_view user) {
            return privateJson(deleteCalendarEvent(connection, deadline, user, request.params.at("id").as_string()));
        });
    });
}

void addScheduleRoutes(portus::HttpServerOptions& options, const std::shared_ptr<ExternalRoutes>& routes) {
    const std::string base = "/api/external/schedules";
    using List = Json (*)(DbConnection&, DbDeadline, std::string_view);
    using Create = Json (*)(DbConnection&, DbDeadline, std::string_view, const Json&);
    const auto add = [&](const std::string& path, List list, Create create, PlanKind kind) {
        options.routes.emplace_back("GET", base + path, [routes, list](Request& request) {
            return routes->serve(request, "schedules", [list](DbConnection& connection, DbDeadline deadline,
                                                              std::string_view user) {
                return privateJson(list(connection, deadline, user));
            });
        });
        options.routes.emplace_back("POST", base + path, [routes, create](Request& request) {
            const auto body = readBody(request);
            return routes->serve(request, "schedules", [&](DbConnection& connection, DbDeadline deadline,
                                                           std::string_view user) {
                return privateJson(Json::object({{"plan", create(connection, deadline, user, body.get())}}), 201);
            });
        });
        options.routes.emplace_back("DELETE", base + path + "/{id}", [routes, kind](Request& request) {
            return routes->serve(request, "schedules", [&](DbConnection& connection, DbDeadline deadline,
                                                           std::string_view user) {
                return privateJson(deletePlan(connection, deadline, user, request.params.at("id").as_string(), kind));
            });
        });
    };
    add("/plans", listPlans, createPlan, PlanKind::Plan);
    add("/myplans", listMyPlans, createMyPlan, PlanKind::MyPlan);
}
}

void addExternalScheduleRoutes(portus::HttpServerOptions& options, std::shared_ptr<portus::DbPool> pool) {
    auto routes = std::make_shared<ExternalRoutes>(ExternalRoutes{std::move(pool)});
    addCalendarRoutes(options, routes);
    addScheduleRoutes(options, routes);
    options.routes.emplace_back("GET", "/api/external/reminders/reminders", [routes](Request& request) {
        return routes->serve(request, "reminders", [&](DbConnection& connection, DbDeadline deadline,
                                                       std::string_view user) {
            const bool pending = request.query.at("status") == Json("pending");
            return privateJson(listReminders(connection, deadline, user, pending));
        });
    });
}
}
