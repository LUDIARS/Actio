#include "support.hpp"
#include <limits>
#include "write_input.hpp"

namespace actio::collab {
using portus::Json;

const std::string& requireUser(const Call& call, int status) {
    if (call.principal.anonymous()) throw HttpReject(status, "Authentication required");
    return call.principal.id;
}

bool truthy(const Json& value) {
    if (value.is_bool()) return value.as_bool();
    if (value.is_number()) return value.as_number() != 0;
    if (value.is_string()) return !value.as_string().empty();
    return !value.is_null();
}

std::string jsText(const Json& value) {
    if (value.is_string()) return value.as_string();
    if (value.is_object()) return "[object Object]";
    if (!value.is_array()) return value.dump();
    std::string joined;
    bool first = true;
    for (const auto& item : value.items()) {
        if (!std::exchange(first, false)) joined += ',';
        if (!item.is_null()) joined += jsText(item);
    }
    return joined;
}

std::string jsJoin(const Json& array) {
    std::string joined;
    bool first = true;
    for (const auto& item : array.items()) {
        if (!std::exchange(first, false)) joined += ", ";
        if (!item.is_null()) joined += jsText(item);
    }
    return joined;
}

void refuseAsNode() { throw HttpReject(500, "Internal server error"); }

std::optional<std::string> textField(const Json& body, std::string_view key) {
    const auto& value = body.at(key);
    if (value.is_null()) return std::nullopt;
    if (!validString(value)) throw WriteError(std::string(key) + " must be a string");
    return value.as_string();
}

std::optional<std::string> boolField(const Json& body, std::string_view key) {
    const auto& value = body.at(key);
    if (value.is_null()) return std::nullopt;
    if (!value.is_bool()) throw WriteError(std::string(key) + " must be a boolean");
    return value.as_bool() ? "true" : "false";
}

std::optional<std::string> integerField(const Json& body, std::string_view key) {
    const auto& value = body.at(key);
    if (value.is_null()) return std::nullopt;
    if (!isInteger(value, std::numeric_limits<int>::min())) throw WriteError(std::string(key) + " must be an integer");
    return std::to_string(static_cast<int>(value.as_number()));
}

std::string columnText(const Json& body, std::string_view key) {
    auto value = textField(body, key);
    if (!value) refuseAsNode();
    return std::move(*value);
}

std::string isoColumn(std::string_view column) {
    return "to_char(" + std::string(column) + R"sql(, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))sql";
}

std::vector<portus::DbText> bindAll(const std::vector<std::optional<std::string>>& values) {
    std::vector<portus::DbText> params;
    params.reserve(values.size());
    for (const auto& value : values) params.push_back(value ? portus::DbText(*value) : std::nullopt);
    return params;
}

Json oneDocument(const std::vector<portus::DbRow>& rows) {
    return rows.empty() ? Json() : Json::parse(rows.front().at(0).value());
}

Json readList(portus::DbConnection& connection, portus::DbDeadline deadline, const ListQuery& list) {
    constexpr std::size_t chunk = 500;
    const auto first = list.params.size() + 1;
    const std::string direction = list.newestFirst ? " DESC" : "";
    const auto head = "SELECT " + list.document + ", " + list.time + "::text, " + list.id + " FROM " + list.source;
    const auto bound = " AND (" + list.time + ", " + list.id + ") " + (list.newestFirst ? "<" : ">") + " ($"
        + std::to_string(first) + "::timestamp, $" + std::to_string(first + 1) + ")";
    const auto tail = " ORDER BY " + list.time + direction + ", " + list.id + direction + " LIMIT " + std::to_string(chunk);

    auto items = Json::array();
    std::optional<std::pair<std::string, std::string>> after;
    while (true) {
        std::vector<portus::DbText> params(list.params.begin(), list.params.end());
        if (after) {
            params.emplace_back(after->first);
            params.emplace_back(after->second);
        }
        const auto sql = head + (after ? bound : "") + tail;
        const auto rows = connection.query({sql, std::move(params), chunk}, deadline);
        for (const auto& row : rows) items.push_back(Json::parse(row.at(0).value()));
        if (rows.size() < chunk) return items;
        after.emplace(rows.back().at(1).value(), rows.back().at(2).value());
    }
}
}
