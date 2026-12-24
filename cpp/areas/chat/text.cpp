// Domain: external-modules
#include "text.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <memory>
#include <stdexcept>
#ifndef _WIN32
#include <unicode/ucal.h>
#include <unicode/ucol.h>
#include <unicode/uenum.h>
#endif
#include "planning_icu.hpp"
#include "portus/util.hpp"

namespace actio::chat {
namespace {
using portus::Json;

struct Point { char32_t value; std::size_t size; };

// Lenient by design: input was checked where it entered, and WTF-8 surrogates must pass.
Point readPoint(std::string_view text) {
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(text[i]); };
    const auto lead = byte(0);
    const std::size_t size = lead < 0x80 ? 1 : lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
    if (size == 1) return {lead < 0x80 ? static_cast<char32_t>(lead) : U'\ufffd', 1};
    if (text.size() < size) return {U'\ufffd', text.size()};
    char32_t value = lead & (0xffu >> (size + 1));
    for (std::size_t i = 1; i < size; ++i) value = value << 6 | (byte(i) & 0x3fu);
    return {value, size};
}

void writePoint(std::string& out, char32_t value) {
    if (value < 0x80) {
        out += static_cast<char>(value);
    } else if (value < 0x800) {
        out += static_cast<char>(0xc0 | value >> 6);
        out += static_cast<char>(0x80 | (value & 0x3f));
    } else if (value < 0x10000) {
        out += static_cast<char>(0xe0 | value >> 12);
        out += static_cast<char>(0x80 | (value >> 6 & 0x3f));
        out += static_cast<char>(0x80 | (value & 0x3f));
    } else {
        out += static_cast<char>(0xf0 | value >> 18);
        out += static_cast<char>(0x80 | (value >> 12 & 0x3f));
        out += static_cast<char>(0x80 | (value >> 6 & 0x3f));
        out += static_cast<char>(0x80 | (value & 0x3f));
    }
}

bool space(char32_t c) {
    return (c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a)
        || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000 || c == 0xfeff;
}

bool number(std::string_view text, int& out) {
    return allDigits(text) && std::from_chars(text.data(), text.data() + text.size(), out).ec == std::errc{};
}

// Days since 1970-01-01 in the proleptic Gregorian calendar.
std::int64_t dayNumber(int year, int month, int day) {
    const std::int64_t y = year - (month <= 2);
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const std::int64_t yoe = y - era * 400;
    const std::int64_t doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

// Fold case the way V8 canonicalizes zone names before it asks ICU.
const std::map<std::string, std::string>& zoneNames() {
    static const auto names = [] {
        std::map<std::string, std::string> result;
        UErrorCode status = U_ZERO_ERROR;
        const std::unique_ptr<UEnumeration, decltype(&uenum_close)> all(
            ucal_openTimeZoneIDEnumeration(UCAL_ZONE_TYPE_ANY, nullptr, nullptr, &status), uenum_close);
        checkIcu(status);
        int32_t length = 0;
        while (const auto* name = uenum_next(all.get(), &length, &status)) {
            const std::string id(name, static_cast<std::size_t>(length));
            if (id != "Etc/Unknown") result.emplace(portus::to_lower(id), id);
        }
        checkIcu(status);
        return result;
    }();
    return names;
}

// "+09", "+0900" or "+09:00".
bool offsetZone(std::string_view zone) {
    if (zone.size() < 3 || (zone[0] != '+' && zone[0] != '-')) return false;
    int hours = 0, minutes = 0;
    if (!number(zone.substr(1, 2), hours) || hours > 23) return false;
    auto rest = zone.substr(3);
    if (rest.empty()) return true;
    if (rest.starts_with(':')) rest.remove_prefix(1);
    return rest.size() == 2 && number(rest, minutes) && minutes < 60;
}

std::string icuZone(std::string_view zone) {
    if (offsetZone(zone)) return "GMT" + std::string(zone);
    const auto found = zoneNames().find(portus::to_lower(zone));
    return found == zoneNames().end() ? std::string() : found->second;
}

std::string padded(int value, std::size_t width) {
    auto text = std::to_string(value);
    return text.size() < width ? std::string(width - text.size(), '0') + text : text;
}
}

std::u16string toUtf16(std::string_view text) {
    std::u16string out;
    out.reserve(text.size());
    while (!text.empty()) {
        const auto [value, size] = readPoint(text);
        text.remove_prefix(size);
        if (value < 0x10000) {
            out += static_cast<char16_t>(value);
        } else {
            out += static_cast<char16_t>(0xd800 + ((value - 0x10000) >> 10));
            out += static_cast<char16_t>(0xdc00 + ((value - 0x10000) & 0x3ff));
        }
    }
    return out;
}

std::string toUtf8(std::u16string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        char32_t value = text[i];
        if (value >= 0xd800 && value < 0xdc00 && i + 1 < text.size() && text[i + 1] >= 0xdc00 && text[i + 1] < 0xe000)
            value = 0x10000 + ((value - 0xd800) << 10) + (text[++i] - 0xdc00);
        writePoint(out, value);
    }
    return out;
}

std::string_view withoutLeadingSpace(std::string_view text) {
    while (!text.empty()) {
        const auto [value, size] = readPoint(text);
        if (!space(value)) break;
        text.remove_prefix(size);
    }
    return text;
}

std::string trimmed(std::string_view text) {
    text = withoutLeadingSpace(text);
    while (!text.empty()) {
        auto start = text.size() - 1;
        while (start > 0 && (static_cast<unsigned char>(text[start]) & 0xc0) == 0x80) --start;
        if (!space(readPoint(text.substr(start)).value)) break;
        text.remove_suffix(text.size() - start);
    }
    return std::string(text);
}

std::string firstUnits(std::string_view text, std::size_t size) {
    return toUtf8(std::u16string_view(toUtf16(text)).substr(0, size));
}

int localeCompare(std::string_view a, std::string_view b) {
    static const std::unique_ptr<UCollator, decltype(&ucol_close)> collator = [] {
        UErrorCode status = U_ZERO_ERROR;
        std::unique_ptr<UCollator, decltype(&ucol_close)> opened(ucol_open("", &status), ucol_close);
        checkIcu(status);
        return opened;
    }();
    const auto left = toUtf16(a), right = toUtf16(b);
    return ucol_strcoll(collator.get(), left.data(), icuLength(left.size()), right.data(), icuLength(right.size()));
}

bool allDigits(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}

bool allHex(std::string_view text, std::size_t size) {
    return text.size() == size && std::ranges::all_of(text, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    });
}

std::optional<double> parseTime(std::string_view text) {
    // YYYY-MM-DDTHH:MM[:SS[.fraction]](Z|+HH:MM). Every caller stores or receives a time with a zone.
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    double fraction = 0;
    if (text.size() < 17 || text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':'
        || !number(text.substr(0, 4), year) || !number(text.substr(5, 2), month) || !number(text.substr(8, 2), day)
        || !number(text.substr(11, 2), hour) || !number(text.substr(14, 2), minute)) return std::nullopt;
    text.remove_prefix(16);
    if (text.starts_with(':')) {
        if (text.size() < 3 || !number(text.substr(1, 2), second)) return std::nullopt;
        text.remove_prefix(3);
        if (text.starts_with('.')) {
            auto end = std::min(text.find_first_not_of("0123456789", 1), text.size());
            const auto digits = std::string(text.substr(1, std::min<std::size_t>(end - 1, 3)));
            int value = 0;
            if (!number(digits, value)) return std::nullopt;
            fraction = value * (digits.size() == 1 ? 100 : digits.size() == 2 ? 10 : 1);
            text.remove_prefix(end);
        }
    }
    int offset = 0;
    if (text != "Z") {
        int hours = 0, minutes = 0;
        if (text.size() != 6 || (text[0] != '+' && text[0] != '-') || text[3] != ':'
            || !number(text.substr(1, 2), hours) || !number(text.substr(4, 2), minutes)
            || hours > 23 || minutes > 59) return std::nullopt;
        offset = (hours * 60 + minutes) * (text[0] == '-' ? -1 : 1);
    }
    constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    if (month < 1 || month > 12 || day < 1 || day > days[month - 1] + (month == 2 && leap) || minute > 59 || second > 59
        || hour > 24 || (hour == 24 && (minute || second || fraction != 0))) return std::nullopt;
    return static_cast<double>(((dayNumber(year, month, day) * 24 + hour) * 60 + minute - offset) * 60 + second) * 1000
        + fraction;
}

std::string isoTime(double milliseconds) {
    if (!std::isfinite(milliseconds) || std::abs(milliseconds) > 8.64e15) throw std::runtime_error("Invalid time value");
    return portus::iso_time(static_cast<std::int64_t>(milliseconds));
}

std::optional<double> toNumber(std::string_view text) {
    const auto value = trimmed(text);
    if (value.empty()) return 0;
    if (value.size() > 2 && value[0] == '0' && std::string_view("xXoObB").contains(value[1])) {
        const int base = value[1] == 'x' || value[1] == 'X' ? 16 : value[1] == 'o' || value[1] == 'O' ? 8 : 2;
        std::uint64_t parsed = 0;
        const auto end = value.data() + value.size();
        const auto result = std::from_chars(value.data() + 2, end, parsed, base);
        if (result.ec == std::errc{} && result.ptr == end) return static_cast<double>(parsed);
        return std::nullopt;
    }
    const auto digits = std::string_view(value).substr(value[0] == '+' || value[0] == '-');
    if (digits == "Infinity") return value[0] == '-' ? -HUGE_VAL : HUGE_VAL;
    if (digits.empty() || digits.find_first_not_of("0123456789.eE+-") != std::string_view::npos
        || !((digits[0] >= '0' && digits[0] <= '9') || digits[0] == '.')) return std::nullopt;
    double parsed = 0;
    const auto end = digits.data() + digits.size();
    const auto result = std::from_chars(digits.data(), end, parsed);
    if (result.ptr != end || result.ec == std::errc::invalid_argument) return std::nullopt;
    // Out of range is Infinity or 0 in JavaScript; neither is a usable page offset, so it stays invalid here.
    if (result.ec != std::errc{}) return std::nullopt;
    return value[0] == '-' ? -parsed : parsed;
}

LocalClock localClock(std::int64_t now, std::string_view timezone) {
    const auto zone = toUtf16(icuZone(timezone));
    if (zone.empty()) throw std::runtime_error("Invalid time zone");
    UErrorCode status = U_ZERO_ERROR;
    const std::unique_ptr<UCalendar, decltype(&ucal_close)> calendar(
        ucal_open(zone.data(), icuLength(zone.size()), "en", UCAL_GREGORIAN, &status), ucal_close);
    checkIcu(status);
    ucal_setMillis(calendar.get(), static_cast<UDate>(now), &status);
    const auto field = [&](UCalendarDateFields name) { return static_cast<int>(ucal_get(calendar.get(), name, &status)); };
    LocalClock clock{padded(field(UCAL_YEAR), 4) + '-' + padded(field(UCAL_MONTH) + 1, 2) + '-' + padded(field(UCAL_DATE), 2),
                     padded(field(UCAL_HOUR_OF_DAY), 2) + ':' + padded(field(UCAL_MINUTE), 2)};
    checkIcu(status);
    return clock;
}

bool validTimezone(std::string_view timezone) { return !icuZone(timezone).empty(); }

Json parseJson(std::string_view text) {
    portus::JsonParseLimits limits;
    limits.lone_surrogates = portus::JsonLoneSurrogate::keep;
    return Json::parse(text, limits);
}

Json with(Json base, std::initializer_list<Json::Member> changes) {
    for (const auto& [key, value] : changes) base.set(key, value);
    return base;
}

Json without(const Json& base, std::string_view key) {
    auto members = base.members();
    std::erase_if(members, [&](const Json::Member& member) { return member.first == key; });
    return Json::from_members(std::move(members));
}

bool truthy(const Json& value) {
    if (value.is_bool()) return value.as_bool();
    if (value.is_number()) return value.as_number() != 0 && !std::isnan(value.as_number());
    if (value.is_string()) return !value.as_string().empty();
    return !value.is_null();
}

const std::string& textAt(const Json& value, std::string_view key) { return value.at(key).as_string(); }
}
