// Domain: identity-access
#include "api_client_auth.hpp"
#include <algorithm>
#include "bcrypt_verify.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:936475e1 */
#include "../../contracts/api_client_auth_contract.hpp" /* augur-inject:contract-predicate:be368684 */

namespace actio {
namespace {
using portus::Json;

Json invalidCredentials() { return Json::object({{"error", "Invalid credentials"}}); }

// Node updates last_used_at without awaiting it, so a failed write never rejects the request.
void recordLastUse(portus::DbConnection& connection, portus::DbDeadline deadline, const std::string& id) {
    try {
        connection.query({"UPDATE api_clients SET last_used_at = statement_timestamp() AT TIME ZONE 'UTC' WHERE id = $1",
                          {id}, 0}, deadline);
    } catch (const portus::DbTimeout&) {
        throw;
    } catch (const portus::DbDisconnected&) {
        throw;
    } catch (const std::runtime_error&) {
        // The SQL error is complete outside a transaction, so the session stays usable.
    }
}
}

std::optional<ApiCredentials> readApiCredentials(const portus::Headers& headers) {
    const auto* id = headers.find("x-api-client-id");
    const auto* secret = headers.find("x-api-client-secret");
    if (!id || !secret || id->empty() || secret->empty()) return std::nullopt;
    return ApiCredentials{*id, *secret};
}

Json missingCredentialsBody() {
    return Json::object({{"error", "Authentication required"},
                         {"message", "X-API-Client-ID and X-API-Client-Secret headers are required"}});
}

ApiClientRow authenticateApiClientRow(portus::DbConnection& connection, portus::DbDeadline deadline,
                                      const ApiCredentials& credentials, std::string_view scope) {
    if (credentials.clientId.contains('\0')) throw ApiAuthError(401, invalidCredentials());
    const auto rows = connection.query({R"sql(
        SELECT json_build_object('id', id, 'userId', user_id, 'hash', client_secret_hash, 'active', is_active,
            'scopes', scopes)
        FROM api_clients WHERE client_id = $1)sql", {credentials.clientId}, 1}, deadline);
    if (rows.empty() || !rows.front().at(0)) throw ApiAuthError(401, invalidCredentials());
    const auto client = Json::parse(*rows.front().at(0));
    if (client.at("active") != Json(true)) throw ApiAuthError(403, Json::object({{"error", "API client is disabled"}}));
    if (!verifyBcrypt(credentials.clientSecret, client.at("hash").as_string()))
        throw ApiAuthError(401, invalidCredentials());
    const auto& granted = client.at("scopes");
    const auto& scopes = granted.items();
    if (!granted.is_array() || std::ranges::find(scopes, Json(scope)) == scopes.end()) {
        throw ApiAuthError(403, Json::object({
            {"error", "Insufficient scope"}, {"message", "Required scope: " + std::string(scope)},
            {"requiredScopes", Json::array({Json(scope)})}, {"grantedScopes", granted}}));
    }
    recordLastUse(connection, deadline, client.at("id").as_string());
    return {client.at("id").as_string(), client.at("userId").as_string()};
}

std::string authenticateApiClient(portus::DbConnection& connection, portus::DbDeadline deadline,
                                  const ApiCredentials& credentials, std::string_view scope) { return ::augur::invoke_observed(::augur::ContractSpec{"C-55", "f0ba00bf", "src/http/api_client_auth.cpp:62"}, actio::contracts::api_client_auth, [&]() -> std::string { /* augur-inject:contract-wrap:f0ba00bf */
    return authenticateApiClientRow(connection, deadline, credentials, scope).userId;
}, connection, deadline, credentials, scope); /* augur-inject:contract-end:f0ba00bf */ }
}
