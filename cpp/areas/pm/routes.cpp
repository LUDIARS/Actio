#include "routes.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include "analytics.hpp"
#include "evidence.hpp"
#include "merge.hpp"
#include "pm_project_write.hpp"
#include "pm_resource_read.hpp"
#include "task_input.hpp"
#include "write_body.hpp"

namespace actio::pm {
namespace {
using portus::Json;

Json requireTask(HttpCall& call) {
    auto task = readPmTask(call.db(), call.deadline, call.param("taskId"));
    if (task.is_null()) throw HttpReject(404, "Task not found");
    return task;
}

Project requireProject(HttpCall& call) {
    auto project = findProject(call.db(), call.deadline, call.param("id"));
    if (!project) throw HttpReject(404, "Project not found");
    return std::move(*project);
}

portus::Reply updateTaskRoute(HttpCall& call) {
    const auto task = requireTask(call);
    auto input = parseTaskInput(call.request.body);
    if (!input.issues.items().empty())
        throw HttpReject(400, Json::object({{"error", "Invalid request"}, {"issues", std::move(input.issues)}}));
    call.releaseDb();
    return privateJson(editTask(call.services, task, std::move(input.patch)));
}

// The evidence for one task. GitHub failures are part of a 200 answer, not an error status.
Evidence evidenceFor(HttpCall& call, const Json& task) {
    const auto project = findProject(call.db(), call.deadline, task.at("projectId").as_string());
    if (!project) throw HttpReject(404, "Task not found");
    call.releaseDb();
    return collectEvidence(*project, task.at("externalId").as_string(), call.services);
}

Json list(const std::vector<std::string>& values) {
    auto json = Json::array();
    for (const auto& value : values) json.push_back(value);
    return json;
}

portus::RouteDef& migratedRoute(portus::HttpServerOptions& options, std::string_view method, std::string_view path) {
    const auto found = std::ranges::find_if(options.routes, [&](const auto& route) { return route.method == method && route.path == path; });
    if (found == options.routes.end()) throw std::logic_error("PM route is not registered: " + std::string(path));
    return *found;
}

// pm_operations.cpp registers these three before the area can and answers 503 without a Node port. Keep its
// relay for a configured port and answer here otherwise.
void takeOverOperations(Area& area, const std::shared_ptr<Operations>& operations) {
    Area local(area.sharedServices());
    const RouteOptions slow{.timeout = std::chrono::seconds(120), .maxBodyBytes = {}};
    local.route("POST", "/api/pm/projects/{id}/sync", Guard::user(), [operations](HttpCall& call) {
        const auto project = requireProject(call);
        call.releaseDb();
        return privateJson(syncAnswer(*operations, call.services, project, call.principal.id));
    }, slow);
    local.route("GET", "/api/pm/projects/{id}/sync/status", Guard::user(), [operations](HttpCall& call) {
        return privateJson(statusAnswer(*operations, requireProject(call)));
    });
    local.route("DELETE", "/api/pm/projects/{id}", Guard::user(), [operations](HttpCall& call) {
        const auto project = requireProject(call);
        call.releaseDb();
        return privateJson(deleteAnswer(*operations, call.services, project, call.principal.id));
    });
    area.configure([services = area.sharedServices(), routes = std::move(local.routes)](portus::HttpServerOptions& options) {
        for (const auto& own : routes) {
            auto& route = migratedRoute(options, own.method, own.path);
            route.handler = [services, relay = std::move(route.handler), handler = own.handler](portus::RequestContext& request) {
                return delegatedToNode(*services) ? relay(request) : handler(request);
            };
        }
    });
}

// Replaces the migrated route, which stores a fixed owner and leaves out Node's activity log.
void takeOverCreate(Area& area) {
    Area local(area.sharedServices());
    local.route("POST", "/api/pm/projects", Guard::user(), [](HttpCall& call) {
        // The migrated PM routes admit only the local owner, so nobody else could read the project back (N2).
        if (!call.principal.localOwner())
            throw call.services.localMode ? HttpReject(403, "local_access_required") : HttpReject(401, "Authentication required");
        const auto project = createPmProject(call.db(), call.deadline, parseWriteBody(call.request.body), call.principal.id,
                                             call.services.setting("ACTIO_CONFIG_KEY"));
        call.services.activity->write(call.principal.id, "", "PMプロジェクト作成",
            "「" + project.at("name").as_string() + "」(" + project.at("source").as_string() + ")");
        return privateJson(project, 201);
    });
    area.configure([own = local.routes.front()](portus::HttpServerOptions& options) {
        migratedRoute(options, own.method, own.path).handler = own.handler;
    });
}
}

void addRoutes(Area& area, const std::shared_ptr<Operations>& operations) {
    area.route("PUT", "/api/pm/tasks/{taskId}", Guard::user(), updateTaskRoute);
    area.route("GET", "/api/pm/tasks/{taskId}/related-commits", Guard::user(), [](HttpCall& call) {
        const auto task = requireTask(call);
        const auto evidence = evidenceFor(call, task);
        return privateJson(Json::object({{"taskId", task.at("id")}, {"relatedCommits", evidence.commits},
            {"affectedFiles", list(evidence.affected)}, {"error", evidence.error}}));
    }, {.timeout = std::chrono::seconds(120), .maxBodyBytes = {}});
    area.route("GET", "/api/pm/tasks/{taskId}/test-coverage", Guard::user(), [](HttpCall& call) {
        const auto task = requireTask(call);
        const auto evidence = evidenceFor(call, task);
        return privateJson(Json::object({{"taskId", task.at("id")}, {"testFiles", list(evidence.tests.files)},
            {"testCoverage", evidence.tests.coverage}, {"error", evidence.error}}));
    }, {.timeout = std::chrono::seconds(120), .maxBodyBytes = {}});
    area.route("POST", "/api/pm/conflicts/{conflictId}/auto-merge", Guard::user(), [](HttpCall& call) {
        if (!mergeConfigured(call.services)) throw HttpReject(503, "LLM マージの提供元が未設定です。手動で解決してください");
        Database database(call.services);
        return privateJson(autoMerge(database, call.param("conflictId")));
    }, {.timeout = std::chrono::seconds(90), .maxBodyBytes = {}});
    // Progress and Gompertz answer an unknown project with empty figures, as Node does.
    area.route("GET", "/api/pm/projects/{id}/analytics/progress", Guard::user(), [](HttpCall& call) {
        return privateJson(readProgress(call.db(), call.deadline, call.param("id")));
    });
    area.route("GET", "/api/pm/projects/{id}/analytics/gompertz", Guard::user(), [](HttpCall& call) {
        return privateJson(readGompertz(call.db(), call.deadline, call.param("id")));
    });
    area.route("GET", "/api/pm/projects/{id}/analytics/report", Guard::user(), [](HttpCall& call) {
        const auto project = requireProject(call);
        return privateJson(readFullReport(call.db(), call.deadline, project));
    });
    // Node guards the whole prefix, so an unknown address below it is refused before it is a 404.
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE"})
        area.route(method, "/api/pm/{rest:*}", Guard::user(), [](HttpCall&) { return portus::text("404 Not Found", 404); });
    takeOverOperations(area, operations);
    takeOverCreate(area);
}
}
