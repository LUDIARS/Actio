// Domain: sprint-human-gates
#include "phase_routes.hpp"
#include "actio/access/guards.hpp"
#include "../autonomous/breaker.hpp"
#include "../scrum_master/boundary.hpp"
#include "../scrum_master/roles.hpp"
#include "../store/contracts.hpp"
#include "store/phases.hpp"

namespace actio::sprint {
namespace {
using portus::Json;

struct Target { std::string team, sprint; };
Target target(const HttpCall& call) { return {call.param("teamId"), call.param("id")}; }

// Node's requireTeamRole. The route itself stays open because a scrum master is no team member.
void requireTeam(HttpCall& call, const std::string& team, bool leader) {
    const auto& user = call.principal;
    if (user.anonymous() || user.id.starts_with("ai:")) throw HttpReject(403, "Forbidden");
    if (user.role == "admin") {
        call.teamRole = "admin";
        return;
    }
    const auto rows = user.localOwner()
        ? call.db().query({"SELECT 'leader' FROM team_refs WHERE id = $1", {team}, 1}, call.deadline)
        : call.db().query({"SELECT role FROM team_members WHERE team_id = $1 AND user_id = $2", {team, user.id}, 1}, call.deadline);
    const auto role = rows.empty() ? std::string() : rows.front().at(0).value_or("");
    if (role != "leader" && (leader || role != "member")) throw HttpReject(403, "Forbidden");
    call.teamRole = role;
}

// Only a person may approve a phase, so this comes before the team role.
void requirePerson(HttpCall& call, const std::string& team) {
    if (!access::humanLogin(call))
        throw HttpReject(403, "人間のログインで操作してください。サービスの X-Decided-By はフェーズ承認に使えません");
    requireTeam(call, team, true);
}

bool declared(const HttpCall& call) { return call.request.headers.find(scrumMasterHeader) != nullptr; }

// An API key with the scope, or an AI session that reached this PC directly. The assignment is checked later.
Delegate authenticateDelegate(HttpCall& call) {
    const auto& headers = call.request.headers;
    if (headers.combined(scrumMasterHeader) != scrumMasterHolder)
        throw HttpReject(403, "このスクラムマスターは利用できません");
    if (headers.find("x-api-client-id")) {
        const auto client = access::requireApiClient(call, scrumMasterScope).id;
        return {"api-client:" + client, client};
    }
    const auto actor = aiSessionActor(headers.combined("x-actio-ai-session"));
    if (call.principal.access != Access::Loopback || !actor)
        throw HttpReject(403, "この PC の AI セッション ID、またはスクラムマスター用の API キーが必要です");
    return {*actor, std::nullopt};
}

portus::Reply answer(Json view, bool allowed) {
    view.set("allowedToDecide", allowed);
    return privateJson(view);
}
portus::Reply answerDelegate(Json view) {
    const bool manual = view.at("autonomous").is_null();
    return answer(std::move(view), manual);
}

portus::Reply read(HttpCall& call) {
    const auto [team, sprint] = target(call);
    if (declared(call)) {
        verifyScrumMaster(call, team, authenticateDelegate(call));
        return answerDelegate(viewPhase(call, team, sprint));
    }
    requireTeam(call, team, false);
    auto view = viewPhase(call, team, sprint);
    const bool allowed = view.at("autonomous").is_null() && access::humanLogin(call)
        && (call.teamRole == "leader" || call.teamRole == "admin");
    return answer(std::move(view), allowed);
}

portus::Reply context(HttpCall& call) {
    const auto [team, sprint] = target(call);
    if (declared(call)) {
        const auto delegate = authenticateDelegate(call);
        const auto input = parseContext(call.bodyOrNull());
        const auto delegation = scrumMasterDelegation(team, delegate, false);
        return answerDelegate(changeContext(call, team, sprint, scrumMasterActor, input, false, &delegation));
    }
    requirePerson(call, team);
    const auto input = parseContext(call.bodyOrNull());
    return answer(changeContext(call, team, sprint, call.principal.id, input, call.teamRole != "admin"), true);
}

// Whether this approval may start a sprint. Asks Concordia only when it could, and never for a repeated answer.
bool permitStart(HttpCall& call, const Target& at, const Delegate& delegate, const Json& input) {
    if (input.at("action") != Json("approve") || eventOutcome(call, input.at("eventId").as_string())) return false;
    const auto phase = viewPhase(call, at.team, at.sprint).at("state").at("phase");
    if (phase != Json("planning") && phase != Json("next_planning")) return false;
    const auto verdict = checkSprintBreaker(call, call.request.disconnected);
    if (call.request.client_disconnected()) throw portus::FetchCancelled();
    if (verdict == Breaker::Allowed) return true;
    recordBlockedStart(call, at.team, at.sprint, breakerName(verdict), delegate.actor);
    if (verdict == Breaker::Open) throw HttpReject(409, "Concordia が開始を遮断しました");
    throw HttpReject(503, "Concordia の許可を確認できないため保留しました");
}

portus::Reply decide(HttpCall& call) {
    const auto at = target(call);
    const auto& [team, sprint] = at;
    const auto finish = [&](const Outcome& outcome) {
        if (outcome.rejected()) throw HttpReject(409, outcome.reason);
        return viewPhase(call, at.team, at.sprint);
    };
    if (declared(call)) {
        const auto delegate = authenticateDelegate(call);
        const auto input = parseDecision(call.bodyOrNull(), "sm:");
        verifyScrumMaster(call, team, delegate);
        const auto delegation = scrumMasterDelegation(team, delegate, permitStart(call, at, delegate, input));
        return answerDelegate(finish(decidePhaseOnce(call, team, sprint, scrumMasterActor, input, false, &delegation)));
    }
    requirePerson(call, team);
    const auto input = parseDecision(call.bodyOrNull(), "ui:");
    return answer(finish(decidePhaseOnce(call, team, sprint, call.principal.id, input, call.teamRole != "admin")), true);
}
}

void addPhaseRoutes(Area& area) {
    const std::string base = "/api/teams/{teamId}/planning/sprints/{id}/phase";
    const RouteOptions options{.maxBodyBytes = 131072};
    area.route("GET", base, Guard::open(), read, options);
    area.route("PUT", base + "/context", Guard::open(), context, options);
    // The breaker alone may take five seconds.
    area.route("POST", base + "/decisions", Guard::open(), decide,
               {.timeout = std::chrono::seconds(15), .maxBodyBytes = options.maxBodyBytes});
}
}
