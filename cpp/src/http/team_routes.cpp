// Team membership, settings and projects (modules/task/team-member-routes.ts, team/project-routes.ts).
#include "actio/access/guards.hpp"
#include "actio/team/ai_member.hpp"
#include "core_areas.hpp"
#include "team_admin.hpp"
#include "team_settings.hpp"
#include "write_body.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;

// Memberships are edited by administrators and by the local owner, who need not hold the team.
HttpHandler memberAdmin(portus::Reply (*handler)(HttpCall&)) {
    return [handler](HttpCall& call) {
        if (!access::localOwnerOrAdmin(call)) throw HttpReject(403, "Forbidden");
        return handler(call);
    };
}

portus::Reply putMember(HttpCall& call) {
    // Node looks at the ID before it reads the body.
    if (team::isAiMember(call.param("userId"))) throw HttpReject(400, team::ai_member_route_error);
    Json input;
    try {
        input = parseWriteBody(call.request.body);
    } catch (const WriteError& invalid) {
        // Node reads an unparsable or non-object body as a missing role.
        if (invalid.status != 400) throw;
        throw HttpReject(400, "role is required");
    }
    teamMemberRole(input);
    return privateJson(putTeamMember(call.db(), call.deadline, call.request.params.at("teamId").as_string(),
                                     call.request.params.at("userId").as_string(), input));
}

portus::Reply patchSettings(HttpCall& call) {
    const auto team = call.param("teamId");
    if (call.teamRole == "admin" && readTeamSettings(call.db(), call.deadline, team).is_null())
        throw HttpReject(404, "Team not found");
    try {
        const auto patch = parseWriteBody(call.request.body);
        validateTeamSettingsPatch(patch);
        return privateJson(patchTeamSettings(call.db(), call.deadline, team, patch));
    } catch (const TeamSettingsError& invalid) {
        throw HttpReject(400, Json::object({{"error", invalid.what()}, {"issues", invalid.issues}}));
    } catch (const WriteError& invalid) {
        if (std::string_view(invalid.what()) == "invalid_json") throw HttpReject(400, "Invalid JSON body");
        throw;
    }
}
}

void addTeamRoutes(Area& area) {
    area.route("GET", "/api/teams/memberships/{userId}", Guard::open(), memberAdmin([](HttpCall& call) {
        return privateJson(listUserMemberships(call.db(), call.deadline, call.param("userId")));
    }));
    area.route("GET", "/api/teams/{teamId}/members", Guard::teamMember(), [](HttpCall& call) {
        return privateJson(listTeamMembers(call.db(), call.deadline, call.param("teamId")));
    });
    area.route("PUT", "/api/teams/{teamId}/members/{userId}", Guard::open(), memberAdmin(putMember));
    area.route("DELETE", "/api/teams/{teamId}/members/{userId}", Guard::open(), memberAdmin([](HttpCall& call) {
        return privateJson(removeTeamMember(call.db(), call.deadline, call.param("teamId"), call.param("userId")));
    }));
    area.route("GET", "/api/teams/{teamId}/settings", Guard::teamLeader(), [](HttpCall& call) {
        const auto settings = readTeamSettings(call.db(), call.deadline, call.param("teamId"));
        if (settings.is_null()) throw HttpReject(404, "Team not found");
        return privateJson(settings);
    });
    area.route("PATCH", "/api/teams/{teamId}/settings", Guard::teamLeader(), patchSettings);
    area.route("GET", "/api/teams/{teamId}/projects", Guard::teamMember(), [](HttpCall& call) {
        return privateJson(listTeamProjects(call.db(), call.deadline, call.param("teamId")));
    });
}
}
