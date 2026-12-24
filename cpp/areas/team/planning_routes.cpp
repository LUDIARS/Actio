// Domain: team-management
#include "actio/access/guards.hpp"
#include "portus/util.hpp"
#include "project_sprints.hpp"
#include "routes.hpp"
#include "sprint_transfer.hpp"

namespace actio::team {
namespace {
using portus::Json;

portus::Reply postTransfer(HttpCall& call) {
    if (!access::localOwnerOrAdmin(call)) throw HttpReject(403, "Forbidden");
    const auto input = parseSprintTransfer(call.bodyOrNull());
    if (!input.transfer)
        throw HttpReject(400, Json::object({{"error", "Invalid sprint transfer"}, {"issues", input.issues}}));
    return privateJson(transferTeamSprints(call.db(), call.deadline, *input.transfer, call.principal.id));
}

portus::Reply getProjectSprints(HttpCall& call) {
    if (!access::loopbackOrAdmin(call)) throw HttpReject(403, "Forbidden");
    const auto code = call.param("code");
    const auto summary = code.empty() ? Json() : readProjectSprints(call.db(), call.deadline, code, portus::now_ms());
    if (summary.is_null()) throw HttpReject(404, "unknown_project");
    return privateJson(summary);
}
}

void addPlanningRoutes(Area& area) {
    area.route("POST", "/api/teams/planning/sprint-transfers", Guard::open(), postTransfer,
               {.timeout = std::chrono::seconds(20), .maxBodyBytes = {}});
    area.route("GET", "/api/projects/cc/{code}/sprints", Guard::open(), getProjectSprints);
}
}
