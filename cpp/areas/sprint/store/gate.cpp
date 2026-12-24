// Domain: sprint-human-gates
#include "gate.hpp"
#include "all_rows.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
std::string rowsOf(std::string_view select, std::string_view paging, std::string_view lock) {
    return "SELECT row_to_json(q)::text FROM (" + std::string(select) + std::string(paging) + std::string(lock) + ") q";
}

std::vector<portus::DbText> bound(const Args& args) {
    std::vector<portus::DbText> params;
    params.reserve(args.size());
    for (const auto& arg : args) params.push_back(arg ? portus::DbText(*arg) : portus::DbText());
    return params;
}
}

std::vector<portus::DbRow> Gate::query(std::string_view sql, const Args& args, std::size_t rows) {
    return connection_.query({sql, bound(args), rows}, deadline_);
}

std::optional<Json> Gate::one(std::string_view select, const Args& args, std::string_view lock) {
    const auto rows = query(rowsOf(select, " LIMIT 1", lock), args, 1);
    if (rows.empty()) return std::nullopt;
    return Json::parse(rows.front().at(0).value());
}

std::vector<Json> Gate::all(std::string_view select, const Args& args, std::string_view lock) {
    std::vector<Json> result;
    for (const auto& row : readAllRows(connection_, deadline_, rowsOf(select, {}, lock), bound(args)))
        result.push_back(Json::parse(row.at(0).value()));
    return result;
}

bool Gate::changed(std::string_view statement, const Args& args) { return !query(statement, args, 1).empty(); }

void Gate::run(std::string_view statement, const Args& args) { query(statement, args, 0); }
}
