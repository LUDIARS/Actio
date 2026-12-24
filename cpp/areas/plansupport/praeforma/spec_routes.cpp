// Domain: planning-support
#include "../input/read.hpp"
#include "portus/util.hpp"
#include "backlog.hpp"
#include "client.hpp"
#include "routes.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;
// Pf has 8 seconds to answer, and the database work gets the rest.
const RouteOptions options{.timeout = std::chrono::seconds(10)};

const shape::Type& importShape() {
    using namespace shape;
    static const auto type = object({
        {"fingerprint", text().min(1)}, {"assigneeId", text().min(1)},
        {"existingFingerprint", text().min(1).nullable().optional()}, {"deadline", instant()},
        {"estimatedMinutes", number().integer().positive()}, {"reviewNote", text().trim().min(1).max(5000)}}, Extra::Reject);
    return type;
}

// Node answers every failure inside its try block, a failed query included, with one fixed message.
template<class Read>
Json orUnavailable(const char* message, Read read) {
    try {
        return read();
    } catch (const PraeformaMissing& missing) {
        throw HttpReject(404, missing.what());
    } catch (const std::exception&) {
        throw HttpReject(502, message);
    }
}

portus::Reply listProjects(HttpCall& call) {
    call.releaseDb();
    return privateJson(orUnavailable("Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください",
        [&] {
            try {
                return Json::object({{"items", PraeformaClient(call.services).projects()}});
            } catch (const PraeformaMissing&) {
                throw PraeformaError("the list itself is missing, so PRAEFORMA_URL points elsewhere");
            }
        }));
}

portus::Reply listSpecs(HttpCall& call) {
    call.releaseDb();
    return privateJson(orUnavailable("Pf の仕様一覧を取得できません",
        [&] { return Json::object({{"items", PraeformaClient(call.services).specs(call.param("pid"))}}); }));
}

portus::Reply showSpec(HttpCall& call) {
    call.releaseDb();
    return privateJson(orUnavailable("Pf の仕様を取得できません", [&] {
        const auto project = call.param("pid"), spec = call.param("sid");
        auto detail = PraeformaClient(call.services).spec(project, spec);
        detail.set("existingTask", registeredSpecTask(Sql(call.db(), call.deadline),
            call.param("teamId") + ':' + project + ':' + spec));
        return detail;
    }));
}

portus::Reply importSpec(HttpCall& call) {
    const auto input = readInput(importShape(), call.bodyOrNull());
    call.releaseDb();
    const auto detail = orUnavailable("登録前の Pf 仕様再確認に失敗しました",
        [&] { return PraeformaClient(call.services).spec(call.param("pid"), call.param("sid")); });
    const auto result = registerSpec(Sql(call.db(), call.deadline), call.param("teamId"),
        {call.principal.id, call.principal.localOwner()}, detail, input, portus::now_ms());
    return privateJson(Json::object({{"id", result.id}, {"created", result.created}}), result.created ? 201 : 200);
}
}

void registerSpecRoutes(Area& area) {
    const std::string projects = "/api/teams/{teamId}/planning/praeforma/projects";
    // Projects come in up to 200 pages, but the database is only used before the first one.
    area.route("GET", projects, Guard::teamLeader(), listProjects, options);
    area.route("GET", projects + "/{pid}/specs", Guard::teamLeader(), listSpecs, options);
    area.route("GET", projects + "/{pid}/specs/{sid}", Guard::teamLeader(), showSpec, options);
    area.route("POST", projects + "/{pid}/specs/{sid}/backlog", Guard::teamLeader(), importSpec, options);
}
}
