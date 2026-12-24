// Domain: identity-access
#pragma once
#include <optional>
#include <stdexcept>
#include <string>
#include "portus/db.hpp"
#include "portus/http_message.hpp"
#include "portus/json.hpp"

namespace actio {
// The X-API-Client-ID / X-API-Client-Secret pair an external client sends.
struct ApiCredentials {
    std::string clientId;
    std::string clientSecret;
};

// A rejection carrying the exact status and JSON body Node's requireApiKey answers.
class ApiAuthError : public std::runtime_error {
public:
    // Keep the status and body to answer as they are.
    ApiAuthError(int status, portus::Json body)
        : std::runtime_error("api client rejected"), status(status), body(std::move(body)) {}
    const int status;
    const portus::Json body;
};

// Read both headers; a missing or empty one yields nullopt so the caller answers 401 before any DB lease.
std::optional<ApiCredentials> readApiCredentials(const portus::Headers& headers);

// Node's 401 body for absent credentials.
portus::Json missingCredentialsBody();

// The api_clients row an admitted request belongs to.
struct ApiClientRow {
    std::string id;
    std::string userId;
};

// Resolve the client in Node's order (unknown 401, disabled 403, wrong secret 401, missing scope 403)
// and record its last use. Throws ApiAuthError on rejection.
ApiClientRow authenticateApiClientRow(portus::DbConnection& connection, portus::DbDeadline deadline,
                                      const ApiCredentials& credentials, std::string_view scope);

// The same, for callers that only need the owning user ID.
std::string authenticateApiClient(portus::DbConnection& connection, portus::DbDeadline deadline,
                                  const ApiCredentials& credentials, std::string_view scope);
}
