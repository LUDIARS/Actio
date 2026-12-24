// Domain: administration
#include "input.hpp"
#include <cmath>
#include <cstdlib>
#include "portus/util.hpp"

namespace actio::platform {
using portus::Json;

std::optional<double> parseLeadingInteger(std::string_view text) {
    text = portus::trim(text);
    const bool negative = text.starts_with('-');
    if (negative || text.starts_with('+')) text.remove_prefix(1);
    const auto digits = text.substr(0, text.find_first_not_of("0123456789"));
    if (digits.empty()) return std::nullopt;
    const auto value = std::strtod(std::string(digits).c_str(), nullptr);
    return negative ? -value : value;
}

std::string queryValue(const HttpCall& call, std::string_view name) {
    return call.request.query_first(name).value_or("");
}

std::vector<std::pair<std::string, Json>> entriesOf(const Json& value) {
    std::vector<std::pair<std::string, Json>> entries;
    for (const auto& [key, entry] : value.members()) entries.emplace_back(key, entry);
    for (const auto& entry : value.items()) entries.emplace_back(std::to_string(entries.size()), entry);
    return entries;
}

bool truthy(const Json& value) {
    if (value.is_null()) return false;
    if (value.is_bool()) return value.as_bool();
    if (value.is_number()) return value.as_number() != 0 && !std::isnan(value.as_number());
    return !value.is_string() || !value.as_string().empty();
}

Json jsonBody(const HttpCall& call) {
    if (portus::utf8_valid(call.request.body)) {
        try {
            return Json::parse(call.request.body);
        } catch (const portus::JsonError&) {
            // Answered below.
        }
    }
    throw HttpReject(400, "invalid_json");
}
}
