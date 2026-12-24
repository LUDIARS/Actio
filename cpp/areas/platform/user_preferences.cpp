// Domain: administration
// /api/user-prefs: free-form key and value pairs of the caller. Client settings only, never personal data.
#include "input.hpp"
#include "all_rows.hpp"
#include "portus/postgres_transaction.hpp"
#include "routes.hpp"
#include "write_input.hpp"

namespace actio::platform {
namespace {
using portus::Json;

bool validPreferenceKey(std::string_view key) {
    return !key.empty() && key.size() <= 128
        && key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") == std::string_view::npos;
}

std::string preferenceKey(const HttpCall& call) {
    auto key = call.param("key");
    if (!validPreferenceKey(key)) throw HttpReject(400, "Invalid key");
    return key;
}

portus::Reply list(Call& call) {
    auto preferences = Json::object();
    const auto rows = readAllRows(call.db(), call.deadline, "SELECT key, value FROM user_preferences WHERE user_id = $1",
                                  {call.principal.id});
    for (const auto& row : rows) preferences.set(row.at(0).value(), row.at(1).value());
    return privateJson(Json::object({{"preferences", std::move(preferences)}}));
}

portus::Reply save(HttpCall& call) {
    const auto body = jsonBody(call);
    if (!isObjectLike(body.at("preferences"))) throw HttpReject(400, "preferences object is required");
    const auto entries = entriesOf(body.at("preferences"));
    // Nothing is saved when one entry is wrong.
    for (const auto& [key, value] : entries) {
        if (!validPreferenceKey(key)) throw HttpReject(400, "Invalid key: " + key);
        if (!validString(value) || utf16Length(value.as_string()) > 1024) throw HttpReject(400, "Invalid value for " + key);
    }
    if (!entries.empty()) {
        portus::run_postgres_transaction(call.db(), call.deadline, {}, [&](portus::PostgresTransaction& transaction) {
            for (const auto& [key, value] : entries) {
                transaction.connection().query({
                    "INSERT INTO user_preferences (user_id, key, value, updated_at) "
                    "VALUES ($1, $2, $3, statement_timestamp() AT TIME ZONE 'UTC') "
                    "ON CONFLICT (user_id, key) DO UPDATE SET value = EXCLUDED.value, updated_at = EXCLUDED.updated_at",
                    {call.principal.id, key, value.as_string()}, 1}, call.deadline);
            }
        });
    }
    return list(call);
}
}

void addUserPreferences(Area& area) {
    area.route("GET", "/api/user-prefs", Guard::user(), [](HttpCall& call) { return list(call); });
    area.route("GET", "/api/user-prefs/{key}", Guard::user(), [](HttpCall& call) {
        const auto key = preferenceKey(call);
        const auto rows = call.db().query({"SELECT value FROM user_preferences WHERE user_id = $1 AND key = $2",
                                           {call.principal.id, key}, 1}, call.deadline);
        return privateJson(Json::object({{"key", key}, {"value", rows.empty() ? Json() : Json(rows.front().at(0).value())}}));
    });
    area.route("PUT", "/api/user-prefs", Guard::user(), save);
    area.route("DELETE", "/api/user-prefs/{key}", Guard::user(), [](HttpCall& call) {
        const auto key = preferenceKey(call);
        call.db().query({"DELETE FROM user_preferences WHERE user_id = $1 AND key = $2", {call.principal.id, key}, 1},
                        call.deadline);
        return privateJson(Json::object({{"ok", true}}));
    });
}
}
