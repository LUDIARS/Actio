// The planning screen: backlog groups and order, sprints and the critical path (modules/task/planning/routes.ts).
#include "actio/caller.hpp"
#include "backlog_group_create.hpp"
#include "backlog_plan.hpp"
#include "core_areas.hpp"
#include "planning_read.hpp"
#include "sprint_write.hpp"
#include "task_critical_path.hpp"
#include "write_body.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;

portus::Reply postSprint(HttpCall& call) {
    const auto input = parseWriteBody(call.request.body);
    return privateJson(Json::object({{"sprint", createSprint(call.db(), call.deadline, callerOf(call), call.param("teamId"), input)}}), 201);
}

portus::Reply patchSprint(HttpCall& call) {
    const auto input = parseWriteBody(call.request.body);
    const auto id = call.param("id");
    if (id.empty()) throw WriteError("スプリントが見つかりません", 404);
    return privateJson(Json::object({{"sprint", changeSprint(call.db(), call.deadline, callerOf(call), call.param("teamId"), id, input)}}));
}
}

void addSprintPlanRoutes(Area& area) {
    area.route("GET", "/api/teams/{teamId}/critical-path", Guard::teamMember(), [](HttpCall& call) {
        return privateJson(readTeamCriticalPath(call.db(), call.deadline, call.param("teamId")));
    });
    area.route("GET", "/api/teams/{teamId}/planning", Guard::teamMember(), [](HttpCall& call) {
        return portus::Reply(200, readPlanning(call.db(), call.deadline, call.param("teamId")),
            {{"Content-Type", "application/json; charset=utf-8"}, {"Cache-Control", "no-store"}});
    });
    area.route("POST", "/api/teams/{teamId}/planning/groups", Guard::teamLeader(), [](HttpCall& call) {
        const auto input = parseWriteBody(call.request.body);
        const auto id = createBacklogGroup(call.db(), call.deadline, call.principal.id, call.param("teamId"), input);
        return privateJson(Json::object({{"id", id}}), 201);
    });
    area.route("DELETE", "/api/teams/{teamId}/planning/groups/{id}", Guard::teamLeader(), [](HttpCall& call) {
        return privateJson(ungroupBacklog(call.db(), call.deadline, call.param("teamId"), call.request.params.at("id").as_string()));
    });
    area.route("PUT", "/api/teams/{teamId}/planning/order", Guard::teamLeader(), [](HttpCall& call) {
        return privateJson(reorderBacklog(call.db(), call.deadline, call.param("teamId"), parseWriteBody(call.request.body)));
    });
    area.route("POST", "/api/teams/{teamId}/planning/sprints", Guard::teamLeader(), postSprint);
    area.route("PATCH", "/api/teams/{teamId}/planning/sprints/{id}", Guard::teamLeader(), patchSprint);
    area.route("GET", "/api/teams/{teamId}/planning/sprints/{id}/history", Guard::teamMember(), [](HttpCall& call) {
        return privateJson(readSprintHistory(call.db(), call.deadline, call.param("teamId"), call.request.params.at("id").as_string()));
    });
}
}
