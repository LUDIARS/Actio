// Domain: external-modules
#pragma once
#include <array>
#include <optional>
#include <string>
#include "portus/json.hpp"

namespace actio {
// Personal event columns in statement order:
// title, description, day, period, duration, start_time, end_time, event_type, is_private.
inline constexpr std::array<std::string_view, 9> calendar_event_keys{
    "title", "description", "day", "period", "duration", "startTime", "endTime", "eventType", "isPrivate"};

// SQL text per column (nullopt binds NULL) and whether an update sets the column.
struct CalendarEventValues {
    std::array<std::optional<std::string>, calendar_event_keys.size()> values;
    std::array<bool, calendar_event_keys.size()> present{};
};

// Columns of a new plan as SQL text; days is a JSON array of weekday integers.
struct PlanValues {
    std::string name;
    std::optional<std::string> description;
    std::string days;
    std::string startPeriod;
    std::string duration;
    std::string eventType;
    std::string isPrivate;
};

// Columns of a new my plan as SQL text; weeklySchedule is a JSON object.
struct MyPlanValues {
    std::string name;
    std::optional<std::string> groupId;
    std::string patternType;
    std::optional<std::string> validFrom;
    std::optional<std::string> validUntil;
    std::string weeklySchedule;
    std::string priority;
};

// Apply Node's POST /calendar/events checks and defaults. Throws WriteError 400.
CalendarEventValues calendarEventCreate(const portus::Json& input);
// Collect the fields Node's PUT /calendar/events/:id sets. NOT NULL columns reject null with 400.
CalendarEventValues calendarEventUpdate(const portus::Json& input);
// Apply Node's POST /schedules/plans checks and defaults. Throws WriteError 400.
PlanValues planCreate(const portus::Json& input);
// Apply Node's POST /schedules/myplans checks and defaults. Throws WriteError 400.
MyPlanValues myPlanCreate(const portus::Json& input);
}
