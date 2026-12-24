// Domain: chat-integration
#pragma once
// JavaScript text, time and JSON rules the Node chat module relies on. Strings are UTF-8; an unpaired
// surrogate from a remote service is kept in WTF-8 so that a stored body reads the same in Node.
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include "portus/json.hpp"

namespace actio::chat {
std::u16string toUtf16(std::string_view text);
std::string toUtf8(std::u16string_view text);
// String.prototype.trim, trimStart and slice(0, size). Sizes count UTF-16 units.
std::string trimmed(std::string_view text);
std::string_view withoutLeadingSpace(std::string_view text);
std::string firstUnits(std::string_view text, std::size_t size);
// String.prototype.localeCompare with ICU's root collation.
int localeCompare(std::string_view a, std::string_view b);
bool allDigits(std::string_view text);
bool allHex(std::string_view text, std::size_t size);

// Date.parse for ISO 8601 date-times. Empty where Node gives NaN.
std::optional<double> parseTime(std::string_view text);
// new Date(milliseconds).toISOString(). Throws where Node throws a RangeError.
std::string isoTime(double milliseconds);
// Number(text) as zod's coerce.number() applies it. Empty for NaN.
std::optional<double> toNumber(std::string_view text);

struct LocalClock { std::string date, time; };
// The calendar date and 24-hour time in an IANA zone.
LocalClock localClock(std::int64_t now, std::string_view timezone);
// What `new Intl.DateTimeFormat("en", { timeZone })` accepts.
bool validTimezone(std::string_view timezone);

portus::Json parseJson(std::string_view text);
// {...base, ...changes}: a known key keeps its place, a new one goes last. The stored key order matters because
// a message is compared with its previous copy as text.
portus::Json with(portus::Json base, std::initializer_list<portus::Json::Member> changes);
portus::Json without(const portus::Json& base, std::string_view key);
// JavaScript truthiness.
bool truthy(const portus::Json& value);
// The string value, or empty for anything else.
const std::string& textAt(const portus::Json& value, std::string_view key);
}
