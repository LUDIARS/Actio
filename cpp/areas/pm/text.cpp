// Domain: project-management
#include "text.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <ctime>
#include <format>
#include <memory>
#include "planning_icu.hpp"
#include "planning_unicode.hpp"
#ifndef _WIN32
#include <unicode/ucol.h>
#include <unicode/uloc.h>
#endif

namespace actio::pm {
namespace {
using namespace std::chrono;

std::optional<int> digits(std::string_view text, std::size_t at, std::size_t count) {
    if (at + count > text.size()) return std::nullopt;
    int value = 0;
    for (const char c : text.substr(at, count)) {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + (c - '0');
    }
    return value;
}

std::string dayText(sys_days day) {
    const year_month_day date(day);
    return std::format("{:04}-{:02}-{:02}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                       static_cast<unsigned>(date.day()));
}

std::optional<sys_days> calendarDay(std::string_view text) {
    const auto y = digits(text, 0, 4), m = digits(text, 5, 2), d = digits(text, 8, 2);
    if (!y || !m || !d || text[4] != '-' || text[7] != '-') return std::nullopt;
    const year_month_day date(year(*y), month(static_cast<unsigned>(*m)), day(static_cast<unsigned>(*d)));
    return date.ok() ? std::optional(sys_days(date)) : std::nullopt;
}

using Collator = std::unique_ptr<UCollator, decltype(&ucol_close)>;
Collator openCollator() {
    // V8 reads the bare C/POSIX locale as en-US, while ICU would apply its own POSIX tailoring.
    const std::string_view name = uloc_getDefault();
    UErrorCode status = U_ZERO_ERROR;
    Collator collator(ucol_open(name.starts_with("en_US_POSIX") || name == "c" ? "en_US" : name.data(), &status), ucol_close);
    checkIcu(status);
    return collator;
}
}

bool utf16Less(std::string_view a, std::string_view b) {
    const auto size = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < size; ++i) {
        const auto left = static_cast<unsigned char>(a[i]), right = static_cast<unsigned char>(b[i]);
        if (left == right) continue;
        // Surrogates (four-byte UTF-8) sort below U+E000 to U+FFFF.
        const bool leftAstral = left >= 0xf0, rightAstral = right >= 0xf0;
        if (leftAstral != rightAstral && left >= 0xee && right >= 0xee) return leftAstral;
        return left < right;
    }
    return a.size() < b.size();
}

bool localeLess(std::string_view a, std::string_view b) {
    thread_local const Collator collator = openCollator();
    const auto left = planningUtf16(a), right = planningUtf16(b);
    return ucol_strcoll(collator.get(), left.data(), icuLength(left.size()),
                        right.data(), icuLength(right.size())) == UCOL_LESS;
}

std::optional<std::int64_t> parseIso(std::string_view text) {
    const auto date = text.size() >= 10 ? calendarDay(text) : std::nullopt;
    if (!date) return std::nullopt;
    auto time = time_point_cast<milliseconds>(sys_time<days>(*date));
    if (text.size() == 10) return time.time_since_epoch().count();
    const auto hour = digits(text, 11, 2), minute = digits(text, 14, 2);
    if (text[10] != 'T' || !hour || !minute || *hour > 23 || *minute > 59 || text[13] != ':') return std::nullopt;
    time += hours(*hour) + minutes(*minute);
    std::size_t at = 16;
    if (at < text.size() && text[at] == ':') {
        const auto second = digits(text, at + 1, 2);
        if (!second || *second > 59) return std::nullopt;
        time += seconds(*second);
        at += 3;
        if (at < text.size() && text[at] == '.') {
            int scale = 100, fraction = 0;
            const auto first = ++at;
            for (; at < text.size() && text[at] >= '0' && text[at] <= '9'; ++at, scale /= 10)
                fraction += (text[at] - '0') * scale;
            if (at == first) return std::nullopt;
            time += milliseconds(fraction);
        }
    }
    const auto zone = text.substr(at);
    if (zone == "Z") return time.time_since_epoch().count();
    const auto offsetHours = digits(zone, 1, 2), offsetMinutes = digits(zone, 4, 2);
    if (zone.size() != 6 || (zone[0] != '+' && zone[0] != '-') || zone[3] != ':' || !offsetHours || !offsetMinutes)
        return std::nullopt;
    const auto offset = hours(*offsetHours) + minutes(*offsetMinutes);
    return (zone[0] == '+' ? time - offset : time + offset).time_since_epoch().count();
}

std::string utcDay(std::int64_t epochMs) { return dayText(floor<days>(sys_time<milliseconds>(milliseconds(epochMs)))); }

LocalTime localTime(std::int64_t epochMs) {
    const auto seconds = static_cast<std::time_t>(epochMs / 1000);
    std::tm value{};
#ifdef _WIN32
    if (localtime_s(&value, &seconds) != 0) throw std::runtime_error("Cannot get local time");
#else
    if (!localtime_r(&seconds, &value)) throw std::runtime_error("Cannot get local time");
#endif
    return {std::format("{:04}-{:02}-{:02}", value.tm_year + 1900, value.tm_mon + 1, value.tm_mday),
            value.tm_hour * 60 + value.tm_min};
}

std::string addDays(std::string_view date, int count) {
    const auto day = calendarDay(date);
    if (!day) throw std::invalid_argument("Invalid calendar date");
    return dayText(*day + days(count));
}
}
