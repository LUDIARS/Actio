#include "clients.hpp"
#include <algorithm>
#include "../store/gate.hpp"

namespace actio::sprint {
using portus::Json;

std::string assignableClient(Call& call, const std::string& clientId, std::string_view scope, const char* refusal) {
    Gate gate(call.db(), call.deadline);
    const auto client = gate.one(R"sql(SELECT id, user_id AS "userId", is_active AS "isActive", scopes
        FROM api_clients WHERE client_id = $1)sql", {clientId});
    const auto holds = [&](const Json& scopes) { return std::ranges::find(scopes.items(), Json(scope)) != scopes.items().end(); };
    if (!client || !client->at("isActive").as_bool() || !holds(client->at("scopes"))
        || (call.teamRole != "admin" && client->at("userId") != Json(call.principal.id)))
        throw PlanError(refusal, 403);
    return client->at("id").as_string();
}
}
