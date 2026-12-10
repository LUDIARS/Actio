#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
inline portus::Json queryJsonRows(portus::DbConnection& connection, portus::DbDeadline deadline,
                                  const portus::DbQuery& query) {
    auto result = portus::Json::array();
    for (const auto& row : connection.query(query, deadline))
        result.push_back(portus::Json::parse(row.at(0).value()));
    return result;
}

inline portus::Json queryJsonRow(portus::DbConnection& connection, portus::DbDeadline deadline,
                                 const portus::DbQuery& query) {
    const auto rows = connection.query(query, deadline);
    return rows.empty() ? portus::Json() : portus::Json::parse(rows.front().at(0).value());
}
}
