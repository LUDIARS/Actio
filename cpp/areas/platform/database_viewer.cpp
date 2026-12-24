// Domain: administration
// /api/admin/db: read-only look at any table, for administrators.
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include "actio/log.hpp"
#include "input.hpp"
#include "routes.hpp"
#include "table_json.hpp"

namespace actio::platform {
namespace {
using portus::Json;

portus::Reply failed(const char* what, const std::exception& error) {
    logError(std::string("[admin:db-viewer] ") + what + ": " + error.what());
    return privateJson(Json::object({{"error", what}, {"detail", std::string("Error: ") + error.what()}}), 500);
}

portus::Reply showTable(HttpCall& call) {
    const auto limitText = queryValue(call, "limit"), offsetText = queryValue(call, "offset");
    auto limit = parseLeadingInteger(limitText.empty() ? "50" : limitText);
    if (limit) limit = std::min(*limit, 500.0);
    const auto offset = parseLeadingInteger(offsetText.empty() ? "0" : offsetText);
    const auto name = call.param("tableName");
    if (!isTableName(name)) throw HttpReject(400, "無効なテーブル名です");
    try {
        const auto described = call.db().query({
            "SELECT column_name FROM information_schema.columns WHERE table_schema = 'public' AND table_name = $1 "
            "ORDER BY ordinal_position", {name}, portus::db_max_rows}, call.deadline);
        if (described.empty()) return privateJson(Json::object({{"error", "テーブルが見つかりません"}}), 404);
        auto columns = Json::array();
        for (const auto& row : described) columns.push_back(row.at(0).value());
        // The name passed isTableName, so quoting it cannot be escaped. An identifier takes no parameter.
        const auto quoted = '"' + name + '"';
        const auto counted = call.db().query({"SELECT COUNT(*) FROM " + quoted, {}, 1}, call.deadline);
        // Node puts the raw numbers into the SQL, where PostgreSQL refuses these. Drizzle quotes that statement.
        if (!limit || !offset || *limit < 0 || *offset < 0 || *offset > 9e18) {
            const auto shown = [](const std::optional<double>& number) { return number ? Json(*number).dump() : "NaN"; };
            throw std::invalid_argument("Failed query: SELECT * FROM " + quoted + " LIMIT " + shown(limit) + " OFFSET "
                + shown(offset) + "\nparams: ");
        }
        const auto limitValue = std::to_string(static_cast<std::int64_t>(*limit));
        const auto offsetValue = std::to_string(static_cast<std::int64_t>(*offset));
        const auto page = call.db().command({"SELECT * FROM " + quoted + " LIMIT $1::bigint OFFSET $2::bigint",
                                             {limitValue, offsetValue}, 500}, call.deadline);
        return privateJson(Json::object({
            {"table", name}, {"columns", std::move(columns)}, {"rows", tableRows(page)},
            {"totalRows", std::strtod(counted.at(0).at(0).value().c_str(), nullptr)},
            {"limit", *limit}, {"offset", *offset}}));
    } catch (const std::exception& error) {
        return failed("テーブルデータの取得に失敗しました", error);
    }
}
}

void addDatabaseViewer(Area& area) {
    const auto admin = Guard::hasRole("admin");
    area.route("GET", "/api/admin/db/tables", admin, [](HttpCall& call) {
        try {
            const auto rows = call.db().query({"SELECT table_name FROM information_schema.tables "
                "WHERE table_schema = 'public' ORDER BY table_name", {}, portus::db_max_rows}, call.deadline);
            auto tables = Json::array();
            for (const auto& row : rows) tables.push_back(row.at(0).value());
            return privateJson(Json::object({{"tables", std::move(tables)}}));
        } catch (const std::exception& error) {
            return failed("テーブル一覧の取得に失敗しました", error);
        }
    });
    area.route("GET", "/api/admin/db/tables/{tableName}", admin, showTable);
}
}
