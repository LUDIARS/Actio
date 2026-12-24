// Domain: autonomous-sprint
#include "routes.hpp"
#include "../../store/clients.hpp"
#include "../../store/input.hpp"
#include "actio/access/guards.hpp"
#include "control.hpp"

namespace actio::sprint {
namespace {
using portus::Json;
constexpr double maxRevision = 2147483646;

// Starting or stopping the loop takes a person signed in through Cernere, not the owner of this PC or a service.
Operator requirePerson(const HttpCall& call) {
    if (!access::humanLogin(call)) throw PlanError("Cernere の人間ログインで操作してください", 403);
    return {call.principal.id, call.teamRole == "admin"};
}

Json expectedRevision(const Json& body) { return wholeNumber(body, "expectedRevision", 0, maxRevision); }
double stalledAfterMinutes(const Json& body) { return wholeNumber(body, "stalledAfterMinutes", 1, 10080); }
portus::Reply done(int status = 200) { return privateJson(Json::object({{"ok", true}}), status); }

portus::Reply read(HttpCall& call) {
    const bool canManage = !call.principal.localOwner() && (call.teamRole == "leader" || call.teamRole == "admin");
    return privateJson(Json::object({{"run", readLoop(call, call.param("teamId"))}, {"canManage", canManage}}));
}

portus::Reply enroll(HttpCall& call) {
    const auto actor = requirePerson(call);
    const auto body = call.bodyOrNull();
    requireObject(body, {"sprintId", "clientId", "stalledAfterMinutes"});
    const auto sprint = identity(body.at("sprintId"), "sprintId");
    const auto clientId = identity(body.at("clientId"), "clientId");
    const auto stalled = body.find("stalledAfterMinutes") ? stalledAfterMinutes(body) : 1440;
    const auto client = assignableClient(call, clientId, autonomousScope,
                                         "操作できる有効な自律スプリント用 API クライアントを指定してください");
    enrollLoop(call, call.param("teamId"), sprint, client, stalled, actor);
    return done(201);
}

HttpHandler manage(std::string action) {
    return [action = std::move(action)](HttpCall& call) {
        const auto actor = requirePerson(call);
        const auto body = call.bodyOrNull();
        requireObject(body, {"expectedRevision", "reason"});
        const auto revision = expectedRevision(body);
        manageLoop(call, call.param("teamId"), call.param("sprintId"), revision, action, trimmedText(body, "reason", 2000), actor);
        return done();
    };
}

std::string requireDots(HttpCall& call) { return access::requireApiClient(call, autonomousScope).id; }

portus::Reply readDots(HttpCall& call) {
    const auto client = requireDots(call);
    return privateJson(Json::object({{"run", readLoop(call, call.param("teamId"), client)}}));
}

portus::Reply control(HttpCall& call) {
    const auto client = requireDots(call);
    const auto body = call.bodyOrNull();
    const auto action = body.at("action").as_string();
    auto input = Json::object({{"action", action}});
    if (action == "policy") {
        requireObject(body, {"action", "expectedRevision", "stalledAfterMinutes", "nextSprintId", "reason"});
        input.set("stalledAfterMinutes", stalledAfterMinutes(body));
        const auto* next = body.find("nextSprintId");
        if (!next) throw WriteError("入力内容を確認してください: nextSprintId");
        input.set("nextSprintId", next->is_null() ? Json() : Json(identity(*next, "nextSprintId")));
    } else {
        requireObject(body, {"action", "expectedRevision", "reason"});
        if (action != "pause" && action != "resume" && action != "intervene" && action != "reconcile")
            throw WriteError("入力内容を確認してください: action");
    }
    input.set("expectedRevision", expectedRevision(body));
    input.set("reason", trimmedText(body, "reason", 2000));
    controlLoop(call, call.param("teamId"), client, input);
    return done();
}

portus::Reply claim(HttpCall& call) {
    const auto client = requireDots(call);
    const auto body = call.bodyOrNull();
    requireObject(body, {"expectedRevision", "taskId"});
    const auto revision = expectedRevision(body);
    const auto task = identity(body.at("taskId"), "taskId");
    const auto claimed = claimTask(call, call.param("teamId"), client, revision, task, call.request.disconnected);
    if (claimed.verdict == Breaker::Open) throw HttpReject(409, "Concordia が新規着手を遮断しました");
    if (claimed.verdict == Breaker::Unavailable) throw HttpReject(503, "Concordia の許可を確認できないため保留しました");
    return privateJson(Json::object({{"claimId", claimed.id}, {"taskId", task}}), 201);
}
}

void addAutonomousRoutes(Area& area) {
    const std::string base = "/api/teams/{teamId}/planning/autonomous-sprint";
    const RouteOptions options{.maxBodyBytes = 8192};
    area.route("GET", base, Guard::teamMember(), read, options);
    area.route("POST", base, Guard::teamLeader(), enroll, options);
    for (const char* action : {"pause", "reconcile", "release"})
        area.route("POST", base + "/{sprintId}/" + action, Guard::teamLeader(), manage(action), options);
    // dots has no team role. The loop's own client binding is checked in the store.
    area.route("GET", base + "/dots", Guard::open(), readDots, options);
    area.route("POST", base + "/dots/control", Guard::open(), control, options);
    area.route("POST", base + "/dots/claims", Guard::open(), claim,
               {.timeout = std::chrono::seconds(15), .maxBodyBytes = options.maxBodyBytes});
}
}
