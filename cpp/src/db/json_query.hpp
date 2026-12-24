// Domain: persistence
#pragma once
#include <string_view>
#include <utility>
#include <vector>
#include "all_rows.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Every row of a SELECT of one JSON column.
inline portus::Json queryJsonRows(portus::DbConnection& connection, portus::DbDeadline deadline,
                                  std::string_view select, std::vector<portus::DbText> params) {
    auto result = portus::Json::array();
    for (const auto& row : readAllRows(connection, deadline, select, std::move(params)))
        result.push_back(portus::Json::parse(row.at(0).value()));
    return result;
}

inline portus::Json queryJsonRow(portus::DbConnection& connection, portus::DbDeadline deadline,
                                 const portus::DbQuery& query) {
    const auto rows = connection.query(query, deadline);
    return rows.empty() ? portus::Json() : portus::Json::parse(rows.front().at(0).value());
}
}
