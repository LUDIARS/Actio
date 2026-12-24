// Domain: sprint-human-gates
#include "input.hpp"
#include <algorithm>
#include <cmath>
#include "planning_unicode.hpp"
#include "write_input.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
[[noreturn]] void refuse(std::string_view key) {
    throw WriteError("入力内容を確認してください: " + std::string(key));
}

std::string trimmed(const Json& value, std::string_view key, std::size_t limit) {
    // PostgreSQL text cannot hold NUL. Node fails there with 500 (decided difference Z2).
    if (!validString(value)) refuse(key);
    auto text = trimPlanningInput(value.as_string());
    if (text.empty() || utf16Length(text) > limit) refuse(key);
    return text;
}
}

void requireObject(const Json& input, std::initializer_list<std::string_view> keys) {
    if (!input.is_object()) throw WriteError("入力内容を確認してください");
    for (const auto& [key, value] : input.members())
        if (std::ranges::find(keys, key) == keys.end()) throw WriteError("Unrecognized key: " + key);
}

std::string trimmedText(const Json& input, std::string_view key, std::size_t limit) {
    return trimmed(input.at(key), key, limit);
}

std::string identity(const Json& value, std::string_view key) { return trimmed(value, key, 200); }

double wholeNumber(const Json& input, std::string_view key, double min, double max) {
    const auto& value = input.at(key);
    const auto number = value.as_number(std::nan(""));
    if (!(number >= min && number <= max) || std::trunc(number) != number) refuse(key);
    return number;
}

std::string plainText(const Json& input, std::string_view key, std::size_t limit) {
    const auto& value = input.at(key);
    if (!validString(value) || utf16Length(value.as_string()) > limit) refuse(key);
    return value.as_string();
}

std::string sourceFingerprint(const Json& input) {
    const auto& value = input.at("sourceFingerprint").as_string();
    if (value.size() != 64 || value.find_first_not_of("0123456789abcdef") != std::string::npos) refuse("sourceFingerprint");
    return value;
}
}
