// Domain: persistence
#pragma once
#include <charconv>
#include <chrono>
#include "portus/json.hpp"

namespace actio {
// Epoch seconds of a PostgreSQL `timestamp without time zone` text ("YYYY-MM-DD HH:MM:SS[.ffffff]").
// Actio stores UTC there and Node reads it as UTC, whatever TZ is set.
// Null, infinity and years that JavaScript's Date.parse rejects become null.
inline portus::Json epochSeconds(const portus::Json& timestamp) {
    namespace chrono = std::chrono;
    if (!timestamp.is_string()) return {};
    const std::string_view text = timestamp.as_string();
    if (text.size() < 19 || (text.size() > 19 && text[19] != '.') || text.ends_with(" BC")) return {};
    constexpr std::string_view separators = "-- ::";
    constexpr std::size_t starts[] = {0, 5, 8, 11, 14, 17};
    int parts[6];
    for (std::size_t i = 0; i < 6; ++i) {
        const auto* first = text.data() + starts[i];
        const auto* last = first + (i == 0 ? 4 : 2);
        if (const auto [end, error] = std::from_chars(first, last, parts[i]); error != std::errc{} || end != last) return {};
        if (i > 0 && text[starts[i] - 1] != separators[i - 1]) return {};
    }
    const auto date = chrono::year{parts[0]} / parts[1] / parts[2];
    if (!date.ok()) return {};
    const auto at = chrono::sys_days{date} + chrono::hours{parts[3]} + chrono::minutes{parts[4]} + chrono::seconds{parts[5]};
    return static_cast<long long>(at.time_since_epoch().count());
}
}
