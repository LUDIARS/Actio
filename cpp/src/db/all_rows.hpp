// Domain: persistence
#pragma once
#include <string_view>
#include <vector>
#include "portus/db.hpp"

namespace actio {
// Rows fetched at a time. One field is at most 1 MiB and one result at most 16 MiB, so rows that hold a document or
// free text come 16 at a time. Rows of ids and names may come as many as one query allows.
inline constexpr std::size_t documentRows = portus::db_max_result_bytes / portus::db_max_value_bytes;
inline constexpr std::size_t shortRows = portus::db_max_rows;

// Read every row of a SELECT, however many there are, in the order and from the one snapshot a plain query gives. One
// query returns 1,024 rows at most, so any list that grows with use is read through this. It works inside the
// caller's transaction or opens its own. `select` has no LIMIT of its own and no trailing semicolon.
std::vector<portus::DbRow> readAllRows(portus::DbConnection& connection, portus::DbDeadline deadline,
                                       std::string_view select, std::vector<portus::DbText> params,
                                       std::size_t batch = documentRows);
}
