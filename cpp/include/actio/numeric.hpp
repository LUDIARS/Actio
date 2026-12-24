// Domain: service-runtime
#pragma once
// Checked number conversions (AIFormat §C2.2, §C2.6).
#include <charconv>
#include <concepts>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace actio {
// The whole text as one decimal number. Nothing when it is empty, holds any other character (a leading plus sign or
// blank included) or does not fit T.
template<class T> requires (std::is_arithmetic_v<T> && !std::same_as<T, bool>)
std::optional<T> parseNumber(std::string_view text) {
    T value{};
    const auto* end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
    return value;
}

// The same for text this service or its database wrote, where anything else is a defect: throws std::invalid_argument.
template<class T> requires (std::is_arithmetic_v<T> && !std::same_as<T, bool>)
T requireNumber(std::string_view text) {
    const auto value = parseNumber<T>(text);
    if (!value) throw std::invalid_argument("not a number of the expected type");
    return *value;
}

// Nothing when the value does not survive the conversion.
template<std::integral To, std::integral From>
std::optional<To> checkedNarrow(From value) {
    if (!std::in_range<To>(value)) return std::nullopt;
    return static_cast<To>(value);
}
}
