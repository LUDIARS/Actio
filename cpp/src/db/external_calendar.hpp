// Domain: external-modules
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Throw WriteError 404 "Event not found" unless the personal event belongs to the user.
void requireCalendarEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                          std::string_view event);
// Return {events} of the user with Node's 12 listed fields, bounded by the connection row cap.
portus::Json listCalendarEvents(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user);
// Return the user's full event row, or throw WriteError 404.
portus::Json readCalendarEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                               std::string_view event);
// Insert an event into a free (day, period) slot with Node's defaults; an occupied slot throws WriteError 409.
portus::Json createCalendarEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                                 const portus::Json& input);
// Set the submitted fields and updatedAt, returning the full row.
portus::Json updateCalendarEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                                 std::string_view event, const portus::Json& input);
// Delete the user's event and return Node's {message}.
portus::Json deleteCalendarEvent(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                                 std::string_view event);
}
