// Domain: administration
#include "table_json.hpp"
#include <cstdlib>
#include <optional>
#include "augur/contract_runtime.hpp" /* augur-inject:import:3a8e351e */
#include "contracts/is_table_name_contract.hpp" /* augur-inject:contract-predicate:2bc39199 */

namespace actio::platform {
using portus::Json;

Json columnJson(const std::optional<std::string>& value, std::uint32_t typeOid) {
    if (!value) return {};
    switch (typeOid) {
    case 16: // bool
        return *value == "t";
    case 21: // int2
    case 23: // int4
    case 26: // oid
    case 700: // float4
    case 701: // float8. NaN and the infinities print as null, as JSON.stringify writes them.
        return std::strtod(value->c_str(), nullptr);
    case 114: // json
    case 3802: // jsonb
        return Json::parse(*value);
    default:
        return *value;
    }
}

Json tableRows(const portus::DbCommandResult& result) {
    auto rows = Json::array();
    for (const auto& row : result.rows) {
        auto entry = Json::object();
        for (std::size_t column = 0; column < row.size(); ++column)
            entry.set(result.columns.at(column).name, columnJson(row[column], result.columns[column].type_oid));
        rows.push_back(std::move(entry));
    }
    return rows;
}

bool isTableName(std::string_view name) { return ::augur::invoke_observed(::augur::ContractSpec{"C-124", "c7f11dea", "areas/platform/table_json.cpp:39"}, actio::contracts::is_table_name_contract, [&]() -> bool { /* augur-inject:contract-wrap:c7f11dea */
    return !name.empty() && !(name.front() >= '0' && name.front() <= '9')
        && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string_view::npos;
}, name); /* augur-inject:contract-end:c7f11dea */ }

namespace {
void writePretty(const Json& value, std::size_t depth, std::string& out) {
    const bool object = value.is_object();
    if ((!object && !value.is_array()) || (value.members().empty() && value.items().empty())) {
        out += value.dump();
        return;
    }
    const std::string inner(2 * (depth + 1), ' ');
    bool first = true;
    const auto next = [&] {
        out += first ? "\n" : ",\n";
        first = false;
        out += inner;
    };
    out += object ? '{' : '[';
    for (const auto& [key, entry] : value.members()) {
        next();
        out += portus::json_quote(key) + ": ";
        writePretty(entry, depth + 1, out);
    }
    for (const auto& entry : value.items()) {
        next();
        writePretty(entry, depth + 1, out);
    }
    out += '\n' + std::string(2 * depth, ' ') + (object ? '}' : ']');
}
}

std::string prettyJson(const Json& value) {
    std::string out;
    writePretty(value, 0, out);
    return out;
}
}
