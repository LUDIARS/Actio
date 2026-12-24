// Domain: team-management
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "portus/db.hpp"

namespace actio::team {
// Read any number of rows through the 1,024-row limit of one query. The statement returns the key as its first
// column and contains `key > $1`, `ORDER BY key` and `LIMIT 1024`; the other parameters start at $2.
template<class Visit>
void forEachRow(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view sql,
                std::vector<portus::DbText> rest, Visit visit) {
    std::string after;
    while (true) {
        std::vector<portus::DbText> params{after};
        params.insert(params.end(), rest.begin(), rest.end());
        const auto rows = connection.query({sql, std::move(params), portus::db_max_rows}, deadline);
        for (const auto& row : rows) visit(row);
        if (rows.size() < portus::db_max_rows) return;
        after = rows.back().at(0).value();
    }
}
}
