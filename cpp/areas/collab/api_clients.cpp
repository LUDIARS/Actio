// Domain: external-api
#include "api_clients.hpp"
#include <algorithm>
#include <array>
#include "bcrypt_verify.hpp"
#include "portus/crypto.hpp"
#include "portus/id.hpp"
#include "support.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:013851a8 */
#include "contracts/create_api_client_contract.hpp" /* augur-inject:contract-predicate:cda93253 */

namespace actio::collab {
namespace {
using portus::Json;

constexpr std::array<std::string_view, 6> valid_scopes{
    "calendar", "reminders", "schedules", "tasks", "autonomous-sprint", "scrum-master"};

const std::string& listedClient() {
    static const std::string document = "json_build_object('id', id, 'clientId', client_id, 'name', name, 'scopes', scopes, "
        "'isActive', is_active, 'lastUsedAt', " + isoColumn("last_used_at") + ", 'createdAt', " + isoColumn("created_at") + ")";
    return document;
}

[[noreturn]] void missingClient() { throw WriteError("API client not found", 404); }

void requireScopes(const Json& scopes, bool listValid) {
    if (!scopes.is_array()) throw WriteError("scopes must be an array");
    for (const auto& scope : scopes.items()) {
        if (scope.is_string() && std::ranges::find(valid_scopes, scope.as_string()) != valid_scopes.end()) continue;
        auto message = "Invalid scope: " + jsText(scope);
        if (listValid) {
            message += ". Valid scopes: ";
            for (const auto& valid : valid_scopes) message += std::string(&valid == &valid_scopes.front() ? "" : ", ") + std::string(valid);
        }
        throw WriteError(message);
    }
}

struct Credentials {
    std::string id = "scl_" + portus::hex(portus::random_bytes(16));
    std::string secret = portus::hex(portus::random_bytes(32));
    std::string hash = hashBcrypt(secret);
};

// The only answer that carries a secret.
Json issued(Json client, const Credentials& credentials) {
    client.set("clientId", credentials.id);
    client.set("clientSecret", credentials.secret);
    return client;
}
}

Json listApiClients(Session db, std::string_view user) {
    return readList(db, {listedClient(), "api_clients WHERE user_id = $1", "created_at", "id", {std::string(user)}});
}

Json createApiClient(Session db, std::string_view user, const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-143", "4e7395ab", "areas/collab/api_clients.cpp:57"}, actio::contracts::create_api_client, [&]() -> Json { /* augur-inject:contract-wrap:4e7395ab */
    if (!truthy(input.at("name"))) throw WriteError("name is required");
    const auto name = textField(input, "name");
    const auto scopes = truthy(input.at("scopes")) ? input.at("scopes") : Json::array({"calendar", "reminders", "schedules"});
    requireScopes(scopes, true);
    const Credentials credentials;
    const auto id = portus::uuidv4();
    const auto encoded = scopes.dump();
    const std::string now(sql_now);
    const auto sql = "INSERT INTO api_clients(id, user_id, client_id, client_secret_hash, name, scopes, is_active, "
        "created_at, updated_at) VALUES ($1, $2, $3, $4, $5, $6::jsonb, true, " + now + ", " + now + ") "
        "RETURNING json_build_object('id', id, 'name', name, 'scopes', scopes, 'isActive', is_active, 'createdAt', "
        + isoColumn("created_at") + ")";
    return issued(oneDocument(db.query(sql, {id, user, credentials.id, credentials.hash, *name, encoded})), credentials);
}, db, user, input); /* augur-inject:contract-end:4e7395ab */ }

void requireApiClientOwner(Session db, std::string_view user, std::string_view id) {
    if (db.query("SELECT 1 FROM api_clients WHERE id = $1 AND user_id = $2", {id, user}).empty()) missingClient();
}

Json regenerateApiClient(Session db, std::string_view user, std::string_view id) {
    // Hashing costs CPU, so a foreign or missing key is refused first.
    requireApiClientOwner(db, user, id);
    const Credentials credentials;
    const auto sql = "UPDATE api_clients SET client_id = $3, client_secret_hash = $4, updated_at = " + std::string(sql_now)
        + " WHERE id = $1 AND user_id = $2 "
          "RETURNING json_build_object('id', id, 'name', name, 'scopes', scopes, 'isActive', is_active)";
    auto client = oneDocument(db.query(sql, {id, user, credentials.id, credentials.hash}));
    if (client.is_null()) missingClient();
    return issued(std::move(client), credentials);
}

Json updateApiClient(Session db, std::string_view user, std::string_view id, const Json& input) {
    // Node writes null into these NOT NULL columns and fails.
    for (const auto* key : {"name", "scopes", "isActive"}) {
        if (const auto* value = input.find(key); value && value->is_null()) throw WriteError(std::string(key) + " must not be null");
    }
    std::optional<std::string> scopes;
    if (const auto* requested = input.find("scopes")) {
        requireScopes(*requested, false);
        scopes = requested->dump();
    }
    const std::vector<std::optional<std::string>> values{
        std::string(id), std::string(user), textField(input, "name"), scopes, boolField(input, "isActive")};
    const auto sql = "UPDATE api_clients SET name = COALESCE($3, name), scopes = COALESCE($4::jsonb, scopes), "
        "is_active = COALESCE($5::boolean, is_active), updated_at = " + std::string(sql_now)
        + " WHERE id = $1 AND user_id = $2 RETURNING " + listedClient();
    auto client = oneDocument(db.query(sql, bindAll(values)));
    if (client.is_null()) missingClient();
    return client;
}

std::string deleteApiClient(Session db, std::string_view user, std::string_view id) {
    auto rows = db.query("DELETE FROM api_clients WHERE id = $1 AND user_id = $2 RETURNING name", {id, user});
    if (rows.empty()) missingClient();
    return std::move(rows.front().at(0).value());
}
}
