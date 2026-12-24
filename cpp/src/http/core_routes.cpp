// Domain: service-runtime
#include "actio/core_routes.hpp"
#include "actio/local_owner.hpp"
#include "concordia_catalog.hpp"
#include "core_areas.hpp"

namespace actio {
namespace {
using portus::Json;

portus::Reply ownProfile(HttpCall& call) {
    const auto& user = call.principal;
    if (user.anonymous()) throw HttpReject(401, "No token provided");
    if (user.localOwner()) {
        // The row other tables reference. Once it exists, the profile needs no database.
        if (!call.services.ownerProvisioned.load()) call.db();
        auto owner = localOwnerProfile();
        if (user.access == Access::CfAccess) owner.set("access", "cf-access");
        return privateJson(owner);
    }
    const auto known = call.services.users->find(user.id);
    provisionUser(call.db(), call.deadline, user.id);
    const auto rows = call.db().query({"SELECT major, calendar_access_id FROM users WHERE id = $1", {user.id}, 1}, call.deadline);
    if (rows.empty()) throw HttpReject(404, "User not found");
    const auto text = [&](std::size_t column) { return rows.front().at(column) ? Json(*rows.front().at(column)) : Json(); };
    return privateJson(Json::object({{"id", user.id}, {"name", known.name}, {"email", known.email}, {"role", known.role},
                                     {"major", text(0)}, {"calendarAccessId", text(1)}}));
}

portus::Reply ownTeams(HttpCall& call) {
    const auto& user = call.principal;
    if (user.role == "admin") return privateJson(listAllTeams(call.db(), call.deadline, "admin"));
    return privateJson(user.localOwner() ? listAllTeams(call.db(), call.deadline, "leader")
                                         : listMemberTeams(call.db(), call.deadline, user.id));
}
}

void addCoreRoutes(Area& area) {
    // The name comes from Cernere, which may take longer than one ordinary call.
    area.route("GET", "/api/auth/me", Guard::open(), ownProfile, {.timeout = std::chrono::seconds(25), .maxBodyBytes = {}});
    area.route("GET", "/api/teams", Guard::user(), ownTeams);
    area.route("GET", "/api/projects/cc", Guard::user(),
               [](HttpCall& call) { return privateJson(listCcProjects(call.db(), call.deadline)); });
    addTeamRoutes(area);
    addSprintPlanRoutes(area);
    addGroupEventRoutes(area);
    addIssueRoutes(area);
    addPmRoutes(area);
    addTaskRoutes(area);
}
}
