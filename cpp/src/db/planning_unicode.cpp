// Domain: sprint-human-gates
#include "planning_unicode.hpp"
#include "planning_icu.hpp"
#include "portus/json.hpp"

namespace actio {
namespace {
template<class String, class Convert>
String convertUnicode(Convert convert) {
    UErrorCode status = U_ZERO_ERROR;
    const auto length = convert(nullptr, 0, status);
    if (status != U_BUFFER_OVERFLOW_ERROR) checkIcu(status);
    if (length == 0) return {};
    String result(static_cast<std::size_t>(length), typename String::value_type{});
    status = U_ZERO_ERROR;
    const auto written = convert(result.data(), length, status);
    checkIcu(status);
    if (written != length) throw std::runtime_error("Planning Unicode length changed");
    return result;
}

bool highSurrogate(char16_t value) { return value >= 0xd800 && value <= 0xdbff; }
bool lowSurrogate(char16_t value) { return value >= 0xdc00 && value <= 0xdfff; }
}

std::u16string planningUtf16(std::string_view utf8) {
    if (utf8.empty()) return {};
    return convertUnicode<std::u16string>([&](UChar* out, int32_t capacity, UErrorCode& status) {
        int32_t length = 0;
        u_strFromUTF8(out, capacity, &length, utf8.data(), icuLength(utf8.size()), &status);
        return length;
    });
}

std::string planningUtf8(std::u16string_view utf16) {
    if (utf16.empty()) return {};
    return convertUnicode<std::string>([&](char* out, int32_t capacity, UErrorCode& status) {
        int32_t length = 0;
        u_strToUTF8(out, capacity, &length, utf16.data(), icuLength(utf16.size()), &status);
        return length;
    });
}

std::u16string normalizePlanningTitle(std::u16string_view title) {
    if (title.empty()) return {};
    UErrorCode status = U_ZERO_ERROR;
    const auto* nfkc = unorm2_getNFKCInstance(&status);
    checkIcu(status);
    const auto normalized = convertUnicode<std::u16string>([&](UChar* out, int32_t capacity, UErrorCode& error) {
        return unorm2_normalize(nfkc, title.data(), icuLength(title.size()), out, capacity, &error);
    });
    return convertUnicode<std::u16string>([&](UChar* out, int32_t capacity, UErrorCode& error) {
        return u_strToLower(out, capacity, normalized.c_str(), icuLength(normalized.size()), "", &error);
    });
}

std::string quotePlanningReason(std::u16string_view reason) {
    // Node slices CJK tokens in UTF-16 units. Preserve any unpaired surrogate as a JSON escape.
    std::string json(1, '"');
    const auto append = [&](std::u16string_view text) {
        const auto quoted = portus::json_quote(planningUtf8(text));
        json.append(quoted, 1, quoted.size() - 2);
    };
    std::size_t start = 0;
    for (std::size_t i = 0; i < reason.size(); ++i) {
        const auto value = reason[i];
        if (highSurrogate(value) && i + 1 < reason.size() && lowSurrogate(reason[i + 1])) {
            ++i;
        } else if (highSurrogate(value) || lowSurrogate(value)) {
            append(reason.substr(start, i - start));
            json += "\\u";
            for (const int shift : {12, 8, 4, 0}) json += "0123456789abcdef"[(value >> shift) & 15];
            start = i + 1;
        }
    }
    append(reason.substr(start));
    json += '"';
    return json;
}

std::string trimPlanningInput(std::string_view value) {
    constexpr std::u16string_view whitespace =
        u"\u0009\u000a\u000b\u000c\u000d\u0020\u00a0\u1680\u2000\u2001\u2002\u2003"
        u"\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000\ufeff";
    const auto text = planningUtf16(value);
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::u16string::npos) return {};
    return planningUtf8(std::u16string_view(text).substr(first, text.find_last_not_of(whitespace) - first + 1));
}
}
