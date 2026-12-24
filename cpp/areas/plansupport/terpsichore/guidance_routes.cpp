// Domain: external-modules
#include "../input/read.hpp"
#include "engine.hpp"
#include "portus/util.hpp"
#include "routes.hpp"
#include "store.hpp"
#include "write_input.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;

// Every query key, because the scope rejects unknown ones. The first of repeated values wins, as in Hono.
Json scopeQuery(const portus::RequestContext& request) {
    using namespace shape;
    static const auto type = object({{"projectId", text().min(1).max(200).optional()}, {"sprintId", text().min(1).max(200).optional()}}, Extra::Reject);
    auto query = Json::object();
    const auto parsed = portus::parse_query_string(request.raw_query);
    for (const auto& [key, value] : parsed.members()) query.set(key, request.query_first(key).value_or(value.as_string()));
    return readInput(type, std::move(query));
}

Json assessment(HttpCall& call, const Json& input) {
    const auto plan = readTeamPlan(call.db(), call.deadline, call.param("teamId"));
    return assessTeam(input, plan.tasks, plan.sprints);
}

portus::Reply showPlan(HttpCall& call) {
    const auto query = scopeQuery(call.request);
    const auto &project = query.at("projectId"), &sprint = query.at("sprintId");
    Json saved;
    try {
        saved = loadGuidance(Sql(call.db(), call.deadline), call.param("teamId"), project, sprint);
    } catch (const engine::ShapeError& mismatch) {
        throw HttpReject(400, mismatch.what());
    }
    const auto input = !saved.is_null() ? saved.at("input") : engine::parseInput(Json::object({
        {"projectId", project}, {"sprintId", sprint}, {"goal", Json::object({{"audience", ""}, {"outcome", ""}, {"successSignal", ""}})},
        {"checkpoints", Json::array()}, {"definitions", Json::array()}, {"deferred", Json::array()}}));
    Json report, warning;
    try {
        report = assessment(call, input);
    } catch (const WriteError& stale) {
        // Keep a stored plan editable when the tasks it names were moved or removed.
        if (saved.is_null()) throw;
        warning = stale.what();
    }
    return privateJson(Json::object({{"plan", saved}, {"input", input}, {"report", report}, {"warning", warning}}));
}

portus::Reply assess(HttpCall& call) {
    const auto input = readInput(guidanceInput(), call.bodyOrNull());
    return privateJson(Json::object({{"report", assessment(call, input)}}));
}

portus::Reply savePlan(HttpCall& call) {
    using namespace shape;
    static const auto type = object({{"input", guidanceInput()}, {"revision", number().integer().atLeast(0)},
        {"sourceFingerprint", text().min(1)}}, Extra::Reject);
    const auto value = readInput(type, call.bodyOrNull());
    const auto report = assessment(call, value.at("input"));
    if (report.at("sourceFingerprint") != value.at("sourceFingerprint"))
        throw HttpReject(409, "バックログかスプリントが変わっています。再評価してから保存してください");
    const auto plan = saveGuidance(Sql(call.db(), call.deadline), call.param("teamId"), call.principal.id, value.at("input"),
        value.at("revision"), portus::now_ms());
    return privateJson(Json::object({{"plan", plan}, {"report", report}}));
}

portus::Reply advise(HttpCall& call) {
    const auto input = readInput(guidanceInput(), call.bodyOrNull());
    const auto report = assessment(call, input);
    call.releaseDb();
    const auto& services = call.services;
    try {
        return privateJson(Json::object({{"cards", engine::retrieveAdvice(report, services.setting("GENIUS_URL"),
            services.setting("GENIUS_TOKEN"), services.fetch)}}));
    } catch (const engine::ServiceError& refused) {
        throw HttpReject(refused.status, refused.what());
    }
}
}

Json assessTeam(const Json& input, const Json& tasks, const Json& sprints) {
    try {
        return engine::assess(input, tasks, sprints, portus::now_ms());
    } catch (const engine::GuidanceError& failure) {
        throw WriteError(failure.what(), failure.code == engine::GuidanceError::Code::SprintNotFound ? 404 : 409);
    }
}

void registerGuidanceRoutes(Area& area) {
    const RouteOptions options{.maxBodyBytes = supportBodyLimit};
    const std::string base = "/api/teams/{teamId}/planning/terpsichore";
    area.route("GET", base + "/plan", Guard::teamMember(), showPlan, options);
    area.route("PUT", base + "/plan", Guard::teamLeader(), savePlan, options);
    area.route("POST", base + "/assess", Guard::teamMember(), assess, options);
    area.route("POST", base + "/advice", Guard::teamLeader(), advise, options);
}
}
