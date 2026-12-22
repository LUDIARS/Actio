#pragma once
// Shared by the groups, notification and external API routes of this area.
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "actio/area.hpp"

namespace actio::collab {
// Node reads the actor's name from the retired users.name column, which the candidate never reads (design 4.3).
inline constexpr std::string_view unknown_name = "Unknown";

// The caller's ID, or HttpReject `Authentication required` with the status this Node route answers.
const std::string& requireUser(const Call& call, int status = 401);

// JavaScript's truthiness, for Node's `if (!body.x)` and `body.x || fallback`.
bool truthy(const portus::Json& value);
// JavaScript's String(value), for template literals over unchecked input.
std::string jsText(const portus::Json& value);
// JavaScript's array.join(", ").
std::string jsJoin(const portus::Json& array);

// The answer for input Node passes to the database unchecked and the database refuses.
[[noreturn]] void refuseAsNode();

// Read one body field. Missing and null give nullopt, any other type is 400 "<key> must be ...".
std::optional<std::string> textField(const portus::Json& body, std::string_view key);
std::optional<std::string> boolField(const portus::Json& body, std::string_view key);
std::optional<std::string> integerField(const portus::Json& body, std::string_view key);
// The same for a NOT NULL column without a default, where Node answers 500.
std::string columnText(const portus::Json& body, std::string_view key);

// SQL for a UTC timestamp column as Node's Date serializes it.
std::string isoColumn(std::string_view column);
// The current time as Node's `new Date()` stores it.
inline constexpr std::string_view sql_now = "date_trunc('milliseconds', statement_timestamp() AT TIME ZONE 'UTC')";

std::vector<portus::DbText> bindAll(const std::vector<std::optional<std::string>>& values);
// The single JSON document of the first row, or null when no row matched.
portus::Json oneDocument(const std::vector<portus::DbRow>& rows);

// SELECT <document> FROM <source> in (time, id) order. Node returns whole tables without LIMIT, so rows are read
// in keyset chunks below the connection's row cap.
struct ListQuery {
    std::string document;
    // Tables, joins and the WHERE clause, which must exist: the chunk bound is added with AND.
    std::string source;
    std::string time;
    std::string id;
    std::vector<std::string> params;
    bool newestFirst = false;
};
portus::Json readList(portus::DbConnection& connection, portus::DbDeadline deadline, const ListQuery& list);
}
