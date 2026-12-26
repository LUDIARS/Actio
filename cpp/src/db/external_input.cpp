// Domain: external-api
#include "external_input.hpp"
#include <limits>
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;
enum Column : std::size_t { title, description, day, period, duration, startTime, endTime, eventType, isPrivate };

bool absent(const Json* value) { return !value || value->is_null(); }

std::string keyError(std::string_view key, std::string_view kind) {
    return std::string(key) + " must be " + std::string(kind);
}

// Node's `x || default` treats an empty string like a missing one unless emptyIsMissing is false.
std::optional<std::string> text(const Json& input, std::string_view key, bool emptyIsMissing = true) {
    const auto* value = input.find(key);
    if (absent(value)) return std::nullopt;
    if (!validString(*value)) throw WriteError(keyError(key, "a string"));
    if (emptyIsMissing && value->as_string().empty()) return std::nullopt;
    return value->as_string();
}

std::optional<std::string> integer(const Json& input, std::string_view key) {
    const auto* value = input.find(key);
    if (absent(value)) return std::nullopt;
    if (!isInteger(*value, std::numeric_limits<int>::min())) throw WriteError(keyError(key, "an integer"));
    return std::to_string(static_cast<long long>(value->as_number()));
}

// Node stores `duration || 1`, so 0 also becomes one period.
std::string lengthOrOne(const Json& input) {
    const auto length = integer(input, "duration");
    return !length || *length == "0" ? "1" : *length;
}

// Node stores `isPrivate !== false`; anything but a boolean is rejected rather than read as true.
std::string privacy(const Json& input) {
    const auto* value = input.find("isPrivate");
    if (absent(value)) return "true";
    if (!value->is_bool()) throw WriteError(keyError("isPrivate", "a boolean"));
    return value->as_bool() ? "true" : "false";
}

std::string slot(const Json& value, int max, std::string_view message) {
    if (!isInteger(value, 0, max)) throw WriteError(std::string(message));
    return std::to_string(static_cast<int>(value.as_number()));
}

// The required title or name: Node's `!body.title` rejects missing, null and empty values alike.
std::optional<std::string> required(const Json& input, std::string_view key) {
    const auto* value = input.find(key);
    if (absent(value) || value->is_bool() || (value->is_string() && value->as_string().empty())) return std::nullopt;
    return text(input, key);
}

void updateColumn(CalendarEventValues& out, std::size_t column, const Json& input) {
    const auto key = calendar_event_keys.at(column);
    const auto& value = input.at(key);
    out.present.at(column) = true;
    switch (column) {
    case title: case eventType:
        if (!validString(value)) throw WriteError(keyError(key, "a string"));
        out.values.at(column) = value.as_string();
        break;
    case description: case startTime: case endTime:
        out.values.at(column) = text(input, key, false);
        break;
    case isPrivate:
        if (!value.is_bool()) throw WriteError(keyError(key, "a boolean"));
        out.values.at(column) = value.as_bool() ? "true" : "false";
        break;
    case day:
        out.values.at(column) = slot(value, 6, "day must be 0-6");
        break;
    case period:
        out.values.at(column) = slot(value, 10, "period must be 0-10");
        break;
    default:
        if (value.is_null()) throw WriteError(keyError(key, "an integer"));
        out.values.at(column) = integer(input, key);
    }
}
}

CalendarEventValues calendarEventCreate(const Json& input) {
    auto titleText = required(input, "title");
    const auto* dayValue = input.find("day");
    const auto* periodValue = input.find("period");
    if (!titleText || absent(dayValue) || absent(periodValue)) throw WriteError("title, day, period are required");
    CalendarEventValues out;
    out.present.fill(true);
    out.values.at(title) = std::move(titleText);
    out.values.at(day) = slot(*dayValue, 6, "day must be 0-6");
    out.values.at(period) = slot(*periodValue, 10, "period must be 0-10");
    out.values.at(description) = text(input, "description");
    out.values.at(duration) = lengthOrOne(input);
    out.values.at(startTime) = text(input, "startTime");
    out.values.at(endTime) = text(input, "endTime");
    out.values.at(eventType) = text(input, "eventType").value_or("personal");
    out.values.at(isPrivate) = privacy(input);
    return out;
}

CalendarEventValues calendarEventUpdate(const Json& input) {
    CalendarEventValues out;
    for (std::size_t column = 0; column < calendar_event_keys.size(); ++column) {
        if (input.find(calendar_event_keys.at(column))) updateColumn(out, column, input);
    }
    return out;
}

PlanValues planCreate(const Json& input) {
    auto name = required(input, "name");
    const auto* days = input.find("days");
    const auto* start = input.find("startPeriod");
    const bool noDays = absent(days) || (days->is_array() && days->items().empty());
    if (!name || noDays || absent(start)) throw WriteError("name, days, startPeriod are required");
    if (!days->is_array()) throw WriteError("days must contain values 0-6");
    PlanValues out;
    out.name = std::move(*name);
    out.days = "[";
    for (const auto& weekday : days->items()) {
        if (out.days.size() > 1) out.days += ",";
        out.days += slot(weekday, 6, "days must contain values 0-6");
    }
    out.days += "]";
    out.startPeriod = slot(*start, 10, "startPeriod must be 0-10");
    out.description = text(input, "description");
    out.duration = lengthOrOne(input);
    out.eventType = text(input, "eventType").value_or("personal");
    out.isPrivate = privacy(input);
    return out;
}

MyPlanValues myPlanCreate(const Json& input) {
    auto name = required(input, "name");
    if (!name) throw WriteError("name is required");
    MyPlanValues out;
    out.name = std::move(*name);
    out.patternType = text(input, "patternType").value_or("basic");
    out.priority = out.patternType == "special" ? "10" : "0";
    out.validFrom = text(input, "validFrom");
    out.validUntil = text(input, "validUntil");
    out.groupId = text(input, "groupId");
    const auto* schedule = input.find("weeklySchedule");
    if (absent(schedule)) {
        out.weeklySchedule = "{}";
    } else {
        if (!schedule->is_object()) throw WriteError(keyError("weeklySchedule", "an object"));
        out.weeklySchedule = schedule->dump();
    }
    return out;
}
}
