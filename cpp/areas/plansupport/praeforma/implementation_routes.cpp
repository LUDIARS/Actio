// Domain: planning-support
#include <algorithm>
#include "../input/read.hpp"
#include "actio/access/guards.hpp"
#include "portus/util.hpp"
#include "client.hpp"
#include "implementation.hpp"
#include "routes.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;

// Only a person who signed in with their own token accepts work. The local owner and services may not.
bool canConfirm(const HttpCall& call) {
    return call.principal.access == Access::Token && call.principal.id != "actio-local"
        && (call.teamRole == "leader" || call.teamRole == "admin");
}

Json readManifest(HttpCall& call, const char* unavailable) {
    call.releaseDb();
    Json manifest;
    try {
        manifest = PraeformaClient(call.services).implementationManifest(call.param("pid"));
    } catch (const PraeformaMissing& missing) {
        throw HttpReject(404, missing.what());
    } catch (const std::exception&) {
        throw HttpReject(502, unavailable);
    }
    if (manifest.at("teamId") != Json(call.param("teamId"))) throw HttpReject(403, "Pf プロジェクトのチームが一致しません");
    return manifest;
}

portus::Reply showSubjects(HttpCall& call, bool confirms) {
    const auto manifest = readManifest(call, "Pf の現行仕様を取得できません。接続設定を確認してください");
    const auto& project = manifest.at("projectId").as_string();
    return privateJson(Json::object({{"projectId", project}, {"canConfirm", confirms},
        {"items", listImplementation(Sql(call.db(), call.deadline), {call.param("teamId"), project}, manifest.at("subjects"))}}));
}

portus::Reply list(HttpCall& call) { return showSubjects(call, canConfirm(call)); }

// The same list for an API client acting for a member. The guard is open because the key, not the session, admits the
// caller, and a session sent beside the key must not turn the answer into a person's.
portus::Reply listForService(HttpCall& call) {
    access::requireApiClient(call, "tasks");
    access::requireDecidedBy(call, call.param("teamId"), false);
    return showSubjects(call, false);
}

portus::Reply change(HttpCall& call) {
    const auto input = readInput(implementationActionShape(), call.bodyOrNull());
    // A service may report work or create a backlog; it cannot impersonate a human acceptance click.
    if (input.at("action") == Json("confirm") && !canConfirm(call))
        throw HttpReject(403, "Actio にログインした人間の確認が必要です");
    const auto manifest = readManifest(call, "確認前の Pf 仕様再取得に失敗しました");
    const Json kind = call.param("kind"), id = call.param("id");
    const auto& subjects = manifest.at("subjects").items();
    const auto subject = std::ranges::find_if(subjects,
        [&](const Json& item) { return item.at("kind") == kind && item.at("id") == id; });
    if (subject == subjects.end()) throw HttpReject(404, "仕様・シナリオが見つかりません");
    return privateJson(Json::object({{"item", changeImplementation(Sql(call.db(), call.deadline),
        {call.param("teamId"), manifest.at("projectId").as_string()}, *subject, call.principal.id, input, portus::now_ms())}}));
}
}

void registerImplementationRoutes(Area& area) {
    const RouteOptions options{.timeout = std::chrono::seconds(10), .maxBodyBytes = 131072};
    const std::string base = "/api/teams/{teamId}/planning/praeforma/projects/{pid}/implementation";
    area.route("GET", base, Guard::teamMember(), list, options);
    area.route("GET", base + "/service", Guard::open(), listForService, options);
    area.route("POST", base + "/{kind}/{id}", Guard::teamLeader(), change, options);
}
}
