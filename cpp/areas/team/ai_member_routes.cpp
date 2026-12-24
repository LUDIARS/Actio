// Domain: team-management
// Registering a Concordia delegation template as a team's AI member. The listing stays with the team members.
#include "actio/log.hpp"
#include "actio/team/ai_member.hpp"
#include "concordia_get.hpp"
#include "portus/util.hpp"
#include "routes.hpp"
#include "team_admin.hpp"
#include "text.hpp"

namespace actio::team {
namespace {
using portus::Json;
constexpr const char* unverified =
    "Concordia で delegation template を確認できません。接続を確認して再度登録してください";

struct Template {
    std::string callName;
    Json title;
};

[[noreturn]] void unavailable(const std::string& reason) {
    logWarn("[team-ai-member] Cc の template を確認できませんでした: " + reason);
    throw HttpReject(502, unverified);
}

// An unreachable Concordia is never read as a missing template.
Template lookupTemplate(const Services& services, const std::string& identifier) {
    const auto base = serviceBase(services, "CONCORDIA_URL");
    if (base.empty()) unavailable("CONCORDIA_URL is not configured");
    const auto response = concordiaGet(services, base + "/v1/delegation/templates/" + portus::percent_encode_component(identifier));
    if (!response) unavailable("Concordia is unreachable");
    if (response->status == 404) throw HttpReject(400, "delegation template not found in Concordia");
    if (response->status != 200) unavailable("Concordia returned HTTP " + std::to_string(response->status));
    const auto body = responseJson(*response);
    const auto& found = body.at("template");
    const auto& callName = found.at("call_name").as_string();
    if (!isAiCallName(callName)) unavailable("Concordia returned a template without a usable call_name");
    return {callName, found.at("title").is_string() ? found.at("title") : Json()};
}

portus::Reply putAiMember(HttpCall& call) {
    const auto team = call.param("teamId");
    // Concordia finds a template by its UUID or its call_name; both fit the same characters.
    const auto identifier = call.param("identifier");
    if (!isAiCallName(identifier)) throw HttpReject(400, "identifier must be a delegation template call_name");
    if (call.db().query({"SELECT 1 FROM team_refs WHERE id = $1", {team}, 1}, call.deadline).empty())
        throw HttpReject(404, "Team not found");
    call.releaseDb();
    const auto found = lookupTemplate(call.services, identifier);
    const auto user = std::string(ai_member_prefix) + found.callName;
    call.db().query({"INSERT INTO team_members (team_id, user_id, role) VALUES ($1, $2, $3) "
                     "ON CONFLICT (team_id, user_id) DO UPDATE SET role = EXCLUDED.role",
                     {team, user, ai_member_role}, 0}, call.deadline);
    auto member = teamMemberView(user, ai_member_role);
    member.set("teamId", team);
    member.set("title", found.title);
    return privateJson(Json::object({{"member", std::move(member)}}));
}

portus::Reply removeAiMember(HttpCall& call) {
    const auto callName = call.param("callName");
    if (!isAiCallName(callName)) throw HttpReject(400, "callName must be a delegation template call_name");
    const auto team = call.param("teamId");
    const auto user = std::string(ai_member_prefix) + callName;
    if (call.db().query({"DELETE FROM team_members WHERE team_id = $1 AND user_id = $2 RETURNING role",
                         {team, user}, 1}, call.deadline).empty())
        throw HttpReject(404, "AI member not found");
    return privateJson(Json::object({{"ok", true}}));
}
}

void addAiMemberRoutes(Area& area) {
    // The lookup may take 10 seconds, and the membership is written after it.
    area.route("PUT", "/api/teams/{teamId}/ai-members/{identifier}", Guard::teamLeader(), putAiMember,
               {.timeout = std::chrono::seconds(18), .maxBodyBytes = {}});
    area.route("DELETE", "/api/teams/{teamId}/ai-members/{callName}", Guard::teamLeader(), removeAiMember);
}
}
