// Domain: external-modules
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace actio::plansupport {
// String rules of the JavaScript originals, on UTF-8.
std::string jsTrim(std::string_view text);
// value.replace(/\s+/g, " ").trim()
std::string oneLine(std::string_view text);
// The first `max` code points, with an ellipsis when something was cut.
std::string clipCodePoints(std::string_view text, std::size_t max);
// text.slice(0, units). A surrogate pair cut in half keeps its first half, which JSON writes as an escape.
std::string sliceUtf16(std::string_view text, std::size_t units);
// Number(text): nullopt stands for NaN.
std::optional<double> jsNumber(std::string_view text);
// Accepts what z.iso.datetime({ offset: true }) accepts and returns new Date(text).getTime().
std::optional<std::int64_t> isoInstant(std::string_view text);
}
