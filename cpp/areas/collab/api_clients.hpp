#pragma once
// The keys a signed-in user issues for the external API (modules/external-api/key-management.ts). A key's secret
// leaves this file only in the result of createApiClient and regenerateApiClient.
#include <string_view>
#include "portus/json.hpp"
#include "session.hpp"

namespace actio::collab {
portus::Json listApiClients(Session db, std::string_view user);
// Issue a key. Without scopes it gets calendar, reminders and schedules; "tasks" is only granted when asked for.
portus::Json createApiClient(Session db, std::string_view user, const portus::Json& input);
// Replace both the client ID and the secret of the user's key, or 404.
portus::Json regenerateApiClient(Session db, std::string_view user, std::string_view id);
// 404 unless the key belongs to the user. Runs before the body is read, as in Node.
void requireApiClientOwner(Session db, std::string_view user, std::string_view id);
portus::Json updateApiClient(Session db, std::string_view user, std::string_view id, const portus::Json& input);
// Delete the user's key and return its name, or 404.
std::string deleteApiClient(Session db, std::string_view user, std::string_view id);
}
