// Domain: external-modules
#include "external_calendar.hpp"
#include <string>
#include <vector>
#include "all_rows.hpp"
#include "portus/id.hpp"
#include "external_input.hpp"
#include "external_rows.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:8c3aba23 */
#include "../../contracts/external_calendar_list_contract.hpp" /* augur-inject:contract-predicate:f13aff66 */
#include "../../contracts/external_calendar_create_contract.hpp" /* augur-inject:contract-predicate:3b23d38d */
#include "../../contracts/external_calendar_update_contract.hpp" /* augur-inject:contract-predicate:bc4a53cc */
#include "../../contracts/external_calendar_delete_contract.hpp" /* augur-inject:contract-predicate:df96732c */

namespace actio {
namespace {
using portus::Json;
using portus::DbConnection;
using portus::DbDeadline;

// GET /events maps each row to these 12 fields, leaving out userId and planId.
constexpr std::string_view listedJson = R"sql(json_build_object(
    'id', id, 'title', title, 'description', description, 'day', day, 'period', period, 'duration', duration,
    'startTime', start_time, 'endTime', end_time, 'eventType', event_type, 'isPrivate', is_private,
    'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
    'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')))sql";

// The full Drizzle row of the PostgreSQL personal_events table.
constexpr std::string_view rowJson = R"sql(json_build_object(
    'id', id, 'userId', user_id, 'title', title, 'description', description, 'day', day, 'period', period,
    'duration', duration, 'startTime', start_time, 'endTime', end_time, 'eventType', event_type,
    'planId', plan_id, 'isPrivate', is_private,
    'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
    'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')))sql";

bool unusableId(std::string_view id) { return id.empty() || id.contains('\0'); }

Json single(const std::vector<portus::DbRow>& rows, int status, std::string_view message) {
    if (rows.empty() || !rows.front().at(0)) throw WriteError(std::string(message), status);
    return Json::parse(*rows.front().at(0));
}
}

void requireCalendarEvent(DbConnection& connection, DbDeadline deadline, std::string_view user,
                          std::string_view event) {
    if (unusableId(event)
        || connection.query({"SELECT 1 FROM personal_events WHERE id = $1 AND user_id = $2", {event, user}, 1},
                            deadline).empty())
        throw WriteError("Event not found", 404);
}

Json listCalendarEvents(DbConnection& connection, DbDeadline deadline, std::string_view user) { return ::augur::invoke_observed(::augur::ContractSpec{"C-56", "575170e0", "src/db/external_calendar.cpp:48"}, actio::contracts::external_calendar_list, [&]() -> Json { /* augur-inject:contract-wrap:575170e0 */
    // Node leaves the order to the database; created_at then id keeps pages stable.
    const auto sql = "SELECT " + std::string(listedJson)
        + " FROM personal_events WHERE user_id = $1 ORDER BY created_at, id";
    return Json::object({{"events", parseRows(readAllRows(connection, deadline, sql, {user}))}});
}, connection, deadline, user); /* augur-inject:contract-end:575170e0 */ }

Json readCalendarEvent(DbConnection& connection, DbDeadline deadline, std::string_view user, std::string_view event) {
    if (unusableId(event)) throw WriteError("Event not found", 404);
    const auto sql = "SELECT " + std::string(rowJson) + " FROM personal_events WHERE id = $1 AND user_id = $2";
    return single(connection.query({sql, {event, user}, 1}, deadline), 404, "Event not found");
}

Json createCalendarEvent(DbConnection& connection, DbDeadline deadline, std::string_view user, const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-57", "eca7e93a", "src/db/external_calendar.cpp:61"}, actio::contracts::external_calendar_create, [&]() -> Json { /* augur-inject:contract-wrap:eca7e93a */
    const auto columns = calendarEventCreate(input);
    std::vector<std::optional<std::string>> values{portus::uuidv4(), std::string(user)};
    values.insert(values.end(), columns.values.begin(), columns.values.end());
    // The slot check and the insert are one statement, so a taken slot answers 409 instead of writing.
    const auto sql = R"sql(
        INSERT INTO personal_events(id, user_id, title, description, day, period, duration, start_time, end_time,
            event_type, plan_id, is_private, created_at, updated_at)
        SELECT $1, $2, $3, $4, $5::integer, $6::integer, $7::integer, $8, $9, $10, NULL, $11::boolean,
            statement_timestamp() AT TIME ZONE 'UTC', statement_timestamp() AT TIME ZONE 'UTC'
        WHERE NOT EXISTS (SELECT 1 FROM personal_events WHERE user_id = $2 AND day = $5::integer
            AND period = $6::integer)
        RETURNING )sql" + std::string(rowJson);
    return single(connection.query({sql, bindText(values), 1}, deadline), 409, "Slot already occupied");
}, connection, deadline, user, input); /* augur-inject:contract-end:eca7e93a */ }

Json updateCalendarEvent(DbConnection& connection, DbDeadline deadline, std::string_view user, std::string_view event,
                         const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-58", "fc7823aa", "src/db/external_calendar.cpp:77"}, actio::contracts::external_calendar_update, [&]() -> Json { /* augur-inject:contract-wrap:fc7823aa */
    const auto columns = calendarEventUpdate(input);
    std::vector<std::optional<std::string>> values{std::string(event), std::string(user)};
    for (std::size_t column = 0; column < calendar_event_keys.size(); ++column) {
        values.emplace_back(columns.present.at(column) ? "true" : "false");
        values.push_back(columns.values.at(column));
    }
    // Node always moves updatedAt, even when the body sets nothing else.
    const auto sql = R"sql(
        UPDATE personal_events SET
            title = CASE WHEN $3::boolean THEN $4::text ELSE title END,
            description = CASE WHEN $5::boolean THEN $6::text ELSE description END,
            day = CASE WHEN $7::boolean THEN $8::integer ELSE day END,
            period = CASE WHEN $9::boolean THEN $10::integer ELSE period END,
            duration = CASE WHEN $11::boolean THEN $12::integer ELSE duration END,
            start_time = CASE WHEN $13::boolean THEN $14::text ELSE start_time END,
            end_time = CASE WHEN $15::boolean THEN $16::text ELSE end_time END,
            event_type = CASE WHEN $17::boolean THEN $18::text ELSE event_type END,
            is_private = CASE WHEN $19::boolean THEN $20::boolean ELSE is_private END,
            updated_at = statement_timestamp() AT TIME ZONE 'UTC'
        WHERE id = $1 AND user_id = $2
        RETURNING )sql" + std::string(rowJson);
    return single(connection.query({sql, bindText(values), 1}, deadline), 404, "Event not found");
}, connection, deadline, user, event, input); /* augur-inject:contract-end:fc7823aa */ }

Json deleteCalendarEvent(DbConnection& connection, DbDeadline deadline, std::string_view user, std::string_view event) { return ::augur::invoke_observed(::augur::ContractSpec{"C-59", "9ee525bb", "src/db/external_calendar.cpp:103"}, actio::contracts::external_calendar_delete, [&]() -> Json { /* augur-inject:contract-wrap:9ee525bb */
    if (unusableId(event)
        || connection.query({"DELETE FROM personal_events WHERE id = $1 AND user_id = $2 RETURNING id",
                             {event, user}, 1}, deadline).empty())
        throw WriteError("Event not found", 404);
    return Json::object({{"message", "Event deleted"}});
}, connection, deadline, user, event); /* augur-inject:contract-end:9ee525bb */ }
}
