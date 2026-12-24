// Domain: persistence
#include "all_rows.hpp"
#include <algorithm>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <string>

namespace actio {
namespace {
std::vector<portus::DbRow> fetchAll(portus::DbConnection& connection, portus::DbDeadline deadline,
                                    std::string_view select, std::vector<portus::DbText> params, std::size_t batch) {
    // Every row is wanted, so plan for all of them. By default a cursor is planned for its first tenth.
    connection.query({"SELECT set_config('cursor_tuple_fraction', '1', true)", {}, 1}, deadline);
    connection.query({"DECLARE actio_rows NO SCROLL CURSOR FOR " + std::string(select), std::move(params), 0}, deadline);
    const auto fetch = "FETCH FORWARD " + std::to_string(batch) + " FROM actio_rows";
    std::vector<portus::DbRow> rows;
    while (true) {
        auto next = connection.query({fetch, {}, batch}, deadline);
        const bool last = next.size() < batch;
        std::ranges::move(next, std::back_inserter(rows));
        if (last) break;
    }
    connection.query({"CLOSE actio_rows", {}, 0}, deadline);
    return rows;
}
}

std::vector<portus::DbRow> readAllRows(portus::DbConnection& connection, portus::DbDeadline deadline,
                                       std::string_view select, std::vector<portus::DbText> params, std::size_t batch) {
    // Most lists are short, and one query answers those.
    auto first = connection.query({std::string(select) + " LIMIT " + std::to_string(batch), params, batch}, deadline);
    if (first.size() < batch) return first;
    try {
        connection.begin(deadline);
    } catch (const std::logic_error&) {
        // Refused before anything was sent: the caller's transaction is open, and the cursor can live in it.
        return fetchAll(connection, deadline, select, std::move(params), batch);
    }
    try {
        auto rows = fetchAll(connection, deadline, select, std::move(params), batch);
        connection.commit(deadline);
        return rows;
    } catch (...) {
        try {
            connection.rollback(deadline);
        } catch (const std::exception&) {
            // The first failure is the one to report. The pool discards a connection left inside a transaction.
        }
        throw;
    }
}
}
