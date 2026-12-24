// Domain: project-management
#pragma once
// JavaScript text and time behaviour the PM answers depend on.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace actio::pm {
// Array.prototype.sort's default order: UTF-16 code units, which differs from UTF-8 bytes above U+FFFF.
bool utf16Less(std::string_view a, std::string_view b);
// String.prototype.localeCompare in the process locale.
bool localeLess(std::string_view a, std::string_view b);
// Date.parse for the ISO forms Actio, GitHub and Notion store. Empty for anything else.
std::optional<std::int64_t> parseIso(std::string_view text);
// The UTC calendar day of an epoch time, YYYY-MM-DD.
std::string utcDay(std::int64_t epochMs);

// The server's local clock, which reminders use.
struct LocalTime {
    std::string date;  // YYYY-MM-DD
    int minutes = 0;   // since local midnight
};
LocalTime localTime(std::int64_t epochMs);
// A YYYY-MM-DD date moved by whole days.
std::string addDays(std::string_view date, int days);
}
