#pragma once
#include <algorithm>
#include <iterator>
#include <string>
#include <vector>
#include "portus/db.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio {
// Read any number of rows in batches, so a large project does not hit the row and size limits of one query. It
// runs its own transaction and keeps the order PostgreSQL returns, as Node's unordered SELECT does.
inline std::vector<portus::DbRow> readAllPmRows(portus::DbConnection& connection, portus::DbDeadline deadline,
                                                std::string_view select, std::vector<portus::DbText> params) {
    // Rows can hold 200,000-character descriptions, and one result is limited to 16 MiB.
    constexpr std::size_t batch = 64;
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        connection.query({"DECLARE pm_rows NO SCROLL CURSOR FOR " + std::string(select), std::move(params), 0}, deadline);
        std::vector<portus::DbRow> rows;
        while (true) {
            auto next = connection.query({"FETCH FORWARD 64 FROM pm_rows", {}, batch}, deadline);
            const bool last = next.size() < batch;
            std::ranges::move(next, std::back_inserter(rows));
            if (last) return rows;
        }
    });
}
}
