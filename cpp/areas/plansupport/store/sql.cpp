// Domain: external-modules
#include "sql.hpp"
#include "all_rows.hpp"
#include "planning_scope.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;

std::vector<portus::DbText> views(const Args& args) {
    std::vector<portus::DbText> params;
    params.reserve(args.size());
    for (const auto& arg : args) params.push_back(arg ? portus::DbText(*arg) : portus::DbText());
    return params;
}

// The parsers of postgres.js, with Drizzle's override that leaves dates and times as text.
Json field(std::uint32_t type, const std::optional<std::string>& value) {
    if (!value) return {};
    switch (type) {
    case 16:
        return *value == "t";
    case 114: case 3802:
        return Json::parse(*value, portus::JsonParseLimits{.max_depth = 512});
    case 21: case 23: case 26: case 700: case 701:
        // NaN and the infinities become null in JSON.stringify.
        return value->ends_with("NaN") || value->ends_with("Infinity") ? Json() : Json::parse(*value);
    default:
        return *value;
    }
}
}

std::vector<portus::DbRow> Sql::query(std::string_view sql, const Args& args, std::size_t limit) const {
    return connection_.query({sql, views(args), limit}, deadline_);
}

std::vector<portus::DbRow> Sql::rows(std::string_view select, const Args& args) const {
    return readAllRows(connection_, deadline_, select, views(args));
}

std::optional<portus::DbRow> Sql::row(std::string_view sql, const Args& args) const {
    auto found = query(sql, args, 1);
    return found.empty() ? std::nullopt : std::optional(std::move(found.front()));
}

Json Sql::documents(std::string_view select, const Args& args) const {
    auto all = Json::array();
    for (const auto& row : rows(select, args)) all.push_back(Json::parse(row.at(0).value()));
    return all;
}

std::optional<Json> Sql::record(std::string_view sql, const Args& args) const {
    const auto found = connection_.command({sql, views(args), 1}, deadline_);
    if (found.rows.empty()) return std::nullopt;
    auto record = Json::object();
    for (std::size_t column = 0; column < found.columns.size(); ++column)
        record.set(found.columns[column].name, field(found.columns[column].type_oid, found.rows.front().at(column)));
    return record;
}

void Sql::lockPlan(std::string_view team, bool lockTasks) const {
    lockPlanScopes(connection_, deadline_, {std::string(team)}, lockTasks ? TaskLock::Exclusive : TaskLock::None);
}
}
