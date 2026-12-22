// GET, PUT and DELETE /api/teams/{teamId}/planning/scrum-master (modules/task/scrum-master/role-routes.ts).
#include "role_routes.hpp"
#include "../scrum_master/roles.hpp"
#include "../store/clients.hpp"
#include "../store/input.hpp"

namespace actio::sprint {
namespace {
using portus::Json;
constexpr const char* path = "/api/teams/{teamId}/planning/scrum-master";

// An AI session working as the owner stays traceable in the audit.
std::string auditActor(const HttpCall& call) {
    const auto session = call.principal.access == Access::Loopback
        ? aiSessionActor(call.request.headers.combined("x-actio-ai-session")) : std::nullopt;
    return session ? call.principal.id + " (" + *session + ")" : call.principal.id;
}

portus::Reply read(HttpCall& call) {
    const auto assignment = readScrumMaster(call, call.param("teamId"));
    return privateJson(Json::object({
        {"assignment", !assignment ? Json() : Json::object({
            {"holder", assignment->at("holder")},
            {"delegate", assignment->at("clientId").is_null() ? "local-session" : "api-client"},
            {"assignedBy", assignment->at("assignedBy")},
            {"assignedAt", assignment->at("assignedAt")}})},
        {"canManage", call.teamRole == "leader" || call.teamRole == "admin"}}));
}

portus::Reply assign(HttpCall& call) {
    const auto input = call.bodyOrNull();
    requireObject(input, {"clientId"});
    std::optional<std::string> client;
    if (!input.at("clientId").is_null())
        client = assignableClient(call, identity(input.at("clientId"), "clientId"), scrumMasterScope,
                                  "操作できる有効なスクラムマスター用 API クライアントを指定してください");
    assignScrumMaster(call, call.param("teamId"), client, auditActor(call));
    return privateJson(Json::object({{"ok", true}}));
}

portus::Reply remove(HttpCall& call) {
    removeScrumMaster(call, call.param("teamId"), auditActor(call));
    return privateJson(Json::object({{"ok", true}}));
}
}

void addScrumMasterRoleRoutes(Area& area) {
    const RouteOptions options{.maxBodyBytes = 4096};
    area.route("GET", path, Guard::teamMember(), read, options);
    area.route("PUT", path, Guard::teamLeader(), assign, options);
    area.route("DELETE", path, Guard::teamLeader(), remove, options);
}
}
