// Domain: external-modules
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// The row as Drizzle returns it to Node, with created_at stored as UTC.
inline constexpr std::string_view group_event_document = R"sql(json_build_object(
    'id', id, 'groupId', group_id, 'title', title, 'description', description, 'date', date,
    'endDate', end_date, 'allDay', all_day, 'period', period, 'duration', duration, 'eventType', event_type,
    'createdBy', created_by, 'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')))sql";

// Throw WriteError 403 "Not a member" unless the user belongs to the group, as Node's routes check.
void requireGroupMember(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view group,
                        std::string_view user);
// Throw WriteError 404 "Event not found" unless the event belongs to the group.
void requireGroupEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view group,
                       std::string_view event);
// Return {events} for the group in date order, bounded by the connection row cap.
portus::Json listGroupEvents(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view group);
// Insert an event with Node's defaults and return its row.
portus::Json createGroupEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view group,
                              std::string_view author, const portus::Json& input);
// Set the submitted fields of the group's event and return its row.
portus::Json updateGroupEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view group,
                              std::string_view event, const portus::Json& input);
// Delete the group's event and return {deleted: eventId}.
portus::Json deleteGroupEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view group,
                              std::string_view event);
// Return the deleted title from the same statement for the WebSocket notification.
std::string deleteGroupEventTitle(portus::DbConnection& connection, portus::DbDeadline deadline,
                                  std::string_view group, std::string_view event);
}
