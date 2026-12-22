#include "gate.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
constexpr std::size_t page = 1000;

std::string rowsOf(std::string_view select, std::string_view paging, std::string_view lock) {
    return "SELECT row_to_json(q)::text FROM (" + std::string(select) + std::string(paging) + std::string(lock) + ") q";
}
}

std::vector<portus::DbRow> Gate::query(std::string_view sql, const Args& args, std::size_t rows) {
    std::vector<portus::DbText> params;
    params.reserve(args.size());
    for (const auto& arg : args) params.push_back(arg ? portus::DbText(*arg) : portus::DbText());
    return connection_.query({sql, std::move(params), rows}, deadline_);
}

std::optional<Json> Gate::one(std::string_view select, const Args& args, std::string_view lock) {
    const auto rows = query(rowsOf(select, " LIMIT 1", lock), args, 1);
    if (rows.empty()) return std::nullopt;
    return Json::parse(rows.front().at(0).value());
}

std::vector<Json> Gate::all(std::string_view select, const Args& args, std::string_view lock) {
    std::vector<Json> result;
    for (;;) {
        const auto paging = " LIMIT " + std::to_string(page) + " OFFSET " + std::to_string(result.size());
        const auto rows = query(rowsOf(select, paging, lock), args, page);
        for (const auto& row : rows) result.push_back(Json::parse(row.at(0).value()));
        if (rows.size() < page) return result;
    }
}

bool Gate::changed(std::string_view statement, const Args& args) { return !query(statement, args, 1).empty(); }

void Gate::run(std::string_view statement, const Args& args) { query(statement, args, 0); }
}
