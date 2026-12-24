// Domain: persistence
#pragma once
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include "portus/json.hpp"
#include "portus/env.hpp"

namespace actio {
// The time zone Node would use: TZ when set (an unknown name is UTC), otherwise the machine's. Read once.
inline const std::chrono::time_zone* processZone() {
    static const auto* const zone = [] {
        const auto named = [](std::string_view name) -> const std::chrono::time_zone* {
            try {
                return name.empty() ? std::chrono::current_zone() : std::chrono::locate_zone(name);
            } catch (const std::runtime_error&) {
                return nullptr;
            }
        };
        const auto* found = named(portus::get_env("TZ"));
        return found ? found : std::chrono::locate_zone("UTC");
    }();
    return zone;
}

// Epoch milliseconds of a date text, as JavaScript's Date.parse reads it. A date alone ("2026-12-31") is UTC; a time
// without an offset, and the looser spellings ("2026-1-5", "2026/12/31 9:00"), are local time in `zone`.
// What it reads is the time Node reads (compared from 1900 on, when zones have whole offsets); rarer spellings, such
// as a named month or AM/PM, are rejected instead.
inline std::optional<std::int64_t> parseJsDate(std::string_view text, const std::chrono::time_zone* zone = processZone()) {
    using std::chrono::floor, std::chrono::hours, std::chrono::local_days, std::chrono::local_time, std::chrono::milliseconds, std::chrono::minutes,
        std::chrono::seconds, std::chrono::year;
    // Digits at the front of the text: between `least` and `most` of them, or -1.
    const auto number = [&text](std::size_t least, std::size_t most) {
        std::size_t size = 0;
        int value = 0;
        for (; size < most && size < text.size() && text[size] >= '0' && text[size] <= '9'; ++size)
            value = value * 10 + (text[size] - '0');
        if (size < least) return -1;
        text.remove_prefix(size);
        return value;
    };
    const auto take = [&text](char expected) {
        if (!text.starts_with(expected)) return false;
        text.remove_prefix(1);
        return true;
    };

    const int years = number(4, 4);
    if (years < 0) return std::nullopt;
    int months = 1, days = 1;
    bool iso = true;  // The spelling of the ECMAScript standard, as far as it has been read.
    if (!text.empty()) {
        const char separator = text.front();
        if (separator != '-' && separator != '/') return std::nullopt;
        text.remove_prefix(1);
        const auto part = [&] {
            const auto before = text.size();
            const int value = number(1, 2);
            iso = iso && separator == '-' && before - text.size() == 2;
            return value;
        };
        months = part();
        if (!text.empty()) {
            if (!take(separator)) return std::nullopt;
            days = part();
        } else if (!iso) {
            return std::nullopt;
        }
    }
    if (months < 1 || months > 12 || days < 1 || days > 31) return std::nullopt;

    // Like JavaScript, February 30 is two days after February 28.
    auto at = local_time<milliseconds>{local_days{year{years} / months / 1} + std::chrono::days{days - 1}};
    std::optional<minutes> offset;
    if (text.empty()) {
        if (iso) offset = minutes{0};
    } else {
        const bool spaced = take(' ');
        if (!spaced && (!iso || !(take('T') || take('t')))) return std::nullopt;
        iso = iso && !spaced;
        const int hour = number(spaced ? 1 : 2, 2);
        const int minute = take(':') ? number(2, 2) : -1;
        const int second = take(':') ? number(2, 2) : 0;
        int fraction = 0;
        if (second >= 0 && take('.')) {
            int digits = 0;
            for (; !text.empty() && text.front() >= '0' && text.front() <= '9'; ++digits, text.remove_prefix(1))
                if (digits < 3) fraction = fraction * 10 + (text.front() - '0');
            if (digits == 0) return std::nullopt;
            for (; digits < 3; ++digits) fraction *= 10;
        }
        if (hour < 0 || minute < 0 || second < 0 || minute > 59 || second > 59
            || hour > (minute + second + fraction == 0 ? 24 : 23))
            return std::nullopt;
        at += hours{hour} + minutes{minute} + seconds{second} + milliseconds{fraction};

        if (spaced) take(' ');
        if (take('Z') || take('z')) {
            offset = minutes{0};
        } else if (text.starts_with('+') || text.starts_with('-')) {
            const int sign = take('-') ? -1 : (text.remove_prefix(1), 1);
            const int offsetHours = number(2, 2);
            iso = take(':') && iso;
            const int offsetMinutes = number(2, 2);
            if (offsetHours < 0 || offsetHours > 23 || offsetMinutes < 0 || offsetMinutes > 59) return std::nullopt;
            offset = sign * (hours{offsetHours} + minutes{offsetMinutes});
        }
        if (!text.empty()) return std::nullopt;
    }
    // Outside the standard's spelling JavaScript reads the years 0 to 99 as 1950 to 2049.
    if (!iso && years < 100) return std::nullopt;
    if (offset) return (at.time_since_epoch() - *offset).count();
    // A time that a clock change repeats is the first one; a skipped time keeps the offset from before the change.
    return (at.time_since_epoch() - zone->get_info(floor<seconds>(at)).first.offset).count();
}

// Date.prototype.toISOString. Unlike portus::iso_time it also writes times before 1970 on every platform.
inline std::string jsIsoString(std::int64_t epochMs) {
    using std::chrono::days, std::chrono::floor, std::chrono::hh_mm_ss, std::chrono::milliseconds, std::chrono::sys_time,
        std::chrono::year_month_day;
    const sys_time<milliseconds> at{milliseconds{epochMs}};
    const auto day = floor<days>(at);
    const year_month_day date{day};
    const hh_mm_ss time{at - day};
    const int years = static_cast<int>(date.year());
    char text[40];
    std::snprintf(text, sizeof text, years < 0 || years > 9999 ? "%+07d-%02u-%02uT%02d:%02d:%02d.%03dZ" : "%04d-%02u-%02uT%02d:%02d:%02d.%03dZ",
        years, static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()), static_cast<int>(time.hours().count()),
        static_cast<int>(time.minutes().count()), static_cast<int>(time.seconds().count()), static_cast<int>(time.subseconds().count()));
    return text;
}

// `new Date(value)` for a value of a JSON body: numbers are epoch milliseconds.
inline std::optional<std::int64_t> jsDate(const portus::Json& value) {
    if (value.is_string()) return parseJsDate(value.as_string());
    if (!value.is_number() || !(std::abs(value.as_number()) <= 8.64e15)) return std::nullopt;
    return static_cast<std::int64_t>(value.as_number());
}
}
