// Domain: team-management
#include "text.hpp"
#include <charconv>
#include <chrono>

namespace actio::team {
namespace {
bool alphanumeric(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

std::size_t sequenceLength(unsigned char lead) {
    if (lead < 0x80) return 1;
    if (lead < 0xe0) return 2;
    return lead < 0xf0 ? 3 : 4;
}

// The first half of a surrogate pair in WTF-8, which portus::Json writes back as Node's \udXXX escape.
std::string highSurrogate(std::string_view pair) {
    const auto at = [&](std::size_t index) { return static_cast<unsigned>(static_cast<unsigned char>(pair[index])); };
    const auto point = (at(0) & 0x07) << 18 | (at(1) & 0x3f) << 12 | (at(2) & 0x3f) << 6 | (at(3) & 0x3f);
    const auto high = 0xd800 + ((point - 0x10000) >> 10);
    return {static_cast<char>(0xe0 | high >> 12), static_cast<char>(0x80 | (high >> 6 & 0x3f)),
            static_cast<char>(0x80 | (high & 0x3f))};
}

std::optional<int> digits(std::string_view text, std::size_t from, std::size_t length) {
    int value = 0;
    const auto* begin = text.data() + from;
    const auto [end, error] = std::from_chars(begin, begin + length, value);
    if (error != std::errc() || end != begin + length || *begin == '-') return std::nullopt;
    return value;
}
}

std::string clipUtf16(std::string_view utf8, std::size_t units) {
    std::size_t used = 0;
    for (std::size_t at = 0; at < utf8.size();) {
        const auto length = sequenceLength(static_cast<unsigned char>(utf8[at]));
        const std::size_t width = length == 4 ? 2 : 1;
        if (used + width > units) {
            std::string clipped(utf8.substr(0, at));
            if (width == 2 && used < units && at + 4 <= utf8.size()) clipped += highSurrogate(utf8.substr(at, 4));
            return clipped;
        }
        used += width;
        at += length;
    }
    return std::string(utf8);
}

std::optional<std::int64_t> epochMillis(std::string_view iso) {
    if (iso.size() != 24 || iso[4] != '-' || iso[7] != '-' || iso[10] != 'T' || iso[13] != ':' || iso[16] != ':'
        || iso[19] != '.' || iso[23] != 'Z') return std::nullopt;
    const auto year = digits(iso, 0, 4), month = digits(iso, 5, 2), day = digits(iso, 8, 2);
    const auto hour = digits(iso, 11, 2), minute = digits(iso, 14, 2), second = digits(iso, 17, 2);
    const auto milli = digits(iso, 20, 3);
    if (!year || !month || !day || !hour || !minute || !second || !milli) return std::nullopt;
    using namespace std::chrono;
    const year_month_day date{std::chrono::year(*year), std::chrono::month(static_cast<unsigned>(*month)),
                              std::chrono::day(static_cast<unsigned>(*day))};
    if (!date.ok() || *hour > 23 || *minute > 59 || *second > 59) return std::nullopt;
    const auto at = sys_days(date) + hours(*hour) + minutes(*minute) + seconds(*second) + milliseconds(*milli);
    return duration_cast<milliseconds>(at.time_since_epoch()).count();
}

std::string serviceBase(const Services& services, const std::string& key) {
    auto base = services.setting(key);
    while (base.ends_with('/')) base.pop_back();
    return base;
}

bool ledgerProjectCode(std::string_view code) {
    if (code.empty() || code.size() > 64 || !alphanumeric(code.front())) return false;
    for (const auto c : code) {
        if (!alphanumeric(c) && c != '.' && c != '_' && c != '-') return false;
    }
    return true;
}
}
