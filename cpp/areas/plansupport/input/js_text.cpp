// Domain: planning-support
#include "js_text.hpp"
#include <charconv>
#include <chrono>
#include <cmath>
#include <limits>

namespace actio::plansupport {
namespace {
// Length in bytes of the JavaScript whitespace character at `at`, or 0.
std::size_t whitespaceAt(std::string_view text, std::size_t at) {
    const auto byte = [&](std::size_t index) {
        return index < text.size() ? static_cast<unsigned char>(text[index]) : 0u;
    };
    const auto first = byte(at);
    if (first == ' ' || (first >= '\t' && first <= '\r')) return 1;
    if (first == 0xc2) return byte(at + 1) == 0xa0 ? 2 : 0;
    if (first < 0xe1 || first > 0xef) return 0;
    const auto code = (first & 0x0f) << 12 | (byte(at + 1) & 0x3f) << 6 | (byte(at + 2) & 0x3f);
    return code == 0x1680 || (code >= 0x2000 && code <= 0x200a) || code == 0x2028 || code == 0x2029 || code == 0x202f
        || code == 0x205f || code == 0x3000 || code == 0xfeff ? 3 : 0;
}

bool digits(std::string_view text, std::size_t at, std::size_t count, int& value) {
    if (at + count > text.size()) return false;
    value = 0;
    for (const char digit : text.substr(at, count)) {
        if (digit < '0' || digit > '9') return false;
        value = value * 10 + (digit - '0');
    }
    return true;
}
}

std::string jsTrim(std::string_view text) {
    std::size_t begin = 0;
    while (begin < text.size()) {
        const auto width = whitespaceAt(text, begin);
        if (!width) break;
        begin += width;
    }
    auto end = begin;
    for (auto at = begin; at < text.size();) {
        if (const auto width = whitespaceAt(text, at)) at += width;
        else end = ++at;
    }
    return std::string(text.substr(begin, end - begin));
}

std::string oneLine(std::string_view text) {
    std::string line;
    bool gap = false;
    for (std::size_t at = 0; at < text.size();) {
        if (const auto width = whitespaceAt(text, at)) {
            gap = true;
            at += width;
            continue;
        }
        if (gap && !line.empty()) line += ' ';
        gap = false;
        line += text[at++];
    }
    return line;
}

std::string clipCodePoints(std::string_view text, std::size_t max) {
    std::size_t count = 0;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if ((static_cast<unsigned char>(text[at]) & 0xc0) == 0x80) continue;
        if (count++ == max) return std::string(text.substr(0, at)) + "…";
    }
    return std::string(text);
}

std::string sliceUtf16(std::string_view text, std::size_t units) {
    std::size_t used = 0, at = 0;
    while (at < text.size()) {
        const auto first = static_cast<unsigned char>(text[at]);
        const std::size_t width = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
        const std::size_t cost = width == 4 ? 2 : 1;
        if (used + cost > units) break;
        used += cost;
        at += width;
    }
    std::string head(text.substr(0, at));
    if (at < text.size() && used < units) {
        const auto byte = [&](std::size_t index) { return static_cast<unsigned char>(text[at + index]) & 0x3fu; };
        const auto code = (static_cast<unsigned char>(text[at]) & 0x07u) << 18 | byte(1) << 12 | byte(2) << 6 | byte(3);
        const auto high = 0xd800u + ((code - 0x10000u) >> 10);
        head += {static_cast<char>(0xe0 | high >> 12), static_cast<char>(0x80 | (high >> 6 & 0x3f)), static_cast<char>(0x80 | (high & 0x3f))};
    }
    return head;
}

std::optional<double> jsNumber(std::string_view text) {
    const auto trimmed = jsTrim(text);
    std::string_view rest = trimmed;
    if (rest.empty()) return 0;
    if (rest.size() > 2 && rest[0] == '0') {
        const char kind = static_cast<char>(rest[1] | 0x20);
        if (const int base = kind == 'x' ? 16 : kind == 'o' ? 8 : kind == 'b' ? 2 : 0) {
            double value = 0;
            for (const char digit : rest.substr(2)) {
                const int lower = digit | 0x20;
                const int amount = digit >= '0' && digit <= '9' ? digit - '0' : lower >= 'a' && lower <= 'f' ? lower - 'a' + 10 : 99;
                if (amount >= base) return std::nullopt;
                value = value * base + amount;
            }
            return value;
        }
    }
    const bool negative = rest[0] == '-';
    if (negative || rest[0] == '+') rest.remove_prefix(1);
    double value = 0;
    if (rest == "Infinity") {
        value = std::numeric_limits<double>::infinity();
    } else {
        // from_chars also reads "inf" and "nan", which Number() does not.
        if (rest.empty() || !((rest[0] >= '0' && rest[0] <= '9') || rest[0] == '.')) return std::nullopt;
        const auto parsed = std::from_chars(rest.data(), rest.data() + rest.size(), value);
        if (parsed.ptr != rest.data() + rest.size()) return std::nullopt;
        // Out of range: a negative exponent underflows to 0, anything else overflows.
        if (parsed.ec != std::errc{}) value = rest.contains("e-") || rest.contains("E-") ? 0 : std::numeric_limits<double>::infinity();
    }
    return negative ? -value : value;
}

std::optional<std::int64_t> isoInstant(std::string_view text) {
    using namespace std::chrono;
    int y = 0, m = 0, d = 0, hour = 0, minute = 0, second = 0, milliseconds = 0;
    if (!digits(text, 0, 4, y) || !digits(text, 5, 2, m) || !digits(text, 8, 2, d) || !digits(text, 11, 2, hour)
        || !digits(text, 14, 2, minute) || text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':'
        || hour > 23 || minute > 59) return std::nullopt;
    const year_month_day date{year{y}, month{static_cast<unsigned>(m)}, day{static_cast<unsigned>(d)}};
    if (!date.ok()) return std::nullopt;
    std::size_t at = 16;
    if (at < text.size() && text[at] == ':') {
        if (!digits(text, at + 1, 2, second) || second > 59) return std::nullopt;
        at += 3;
        if (at < text.size() && text[at] == '.') {
            const auto fraction = ++at;
            // Date keeps milliseconds and drops the rest without rounding.
            for (int unit = 100; at < text.size() && text[at] >= '0' && text[at] <= '9'; ++at, unit /= 10)
                milliseconds += (text[at] - '0') * unit;
            if (at == fraction) return std::nullopt;
        }
    }
    int offset = 0;
    const auto zone = text.substr(at);
    if (zone != "Z") {
        int hours = 0, minutes = 0;
        if (zone.size() != 6 || (zone[0] != '+' && zone[0] != '-') || zone[3] != ':' || !digits(zone, 1, 2, hours)
            || !digits(zone, 4, 2, minutes) || hours > 23 || minutes > 59) return std::nullopt;
        offset = (hours * 60 + minutes) * (zone[0] == '-' ? -1 : 1);
    }
    const auto days = sys_days{date}.time_since_epoch().count();
    return ((std::int64_t{days} * 1440 + hour * 60 + minute - offset) * 60 + second) * 1000 + milliseconds;
}
}
