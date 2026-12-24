// Domain: sprint-human-gates
#include "clients.hpp"
#include <algorithm>

namespace actio::sprint {
using portus::Json;
namespace {
bool holds(const Json& scopes, std::string_view scope) {
    return std::ranges::find(scopes.items(), Json(scope)) != scopes.items().end();
}
}

std::string assignableClient(Call& call, const std::string& clientId, std::string_view scope, const char* refusal) {
    Gate gate(call.db(), call.deadline);
    const auto client = gate.one(R"sql(SELECT id, user_id AS "userId", is_active AS "isActive", scopes
        FROM api_clients WHERE client_id = $1)sql", {clientId});
    if (!client || !client->at("isActive").as_bool() || !holds(client->at("scopes"), scope)
        || (call.teamRole != "admin" && client->at("userId") != Json(call.principal.id)))
        throw PlanError(refusal, 403);
    return client->at("id").as_string();
}

bool clientActive(Gate& gate, const std::string& id, std::string_view scope) {
    const auto client = gate.one("SELECT scopes FROM api_clients WHERE id = $1 AND is_active = TRUE", {id}, " FOR SHARE");
    if (!client) return false;
    const auto& scopes = client->at("scopes");
    if (!scopes.is_string()) return holds(scopes, scope);
    try {
        return holds(Json::parse(scopes.as_string()), scope);
    } catch (const portus::JsonError&) {
        return false;  // A damaged scope list authorizes nothing.
    }
}
}
