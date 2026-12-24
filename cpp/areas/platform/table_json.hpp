// Domain: administration
#pragma once
// Rows of any table as JSON, converted by column type the way postgres.js hands them to Node.
#include "portus/db.hpp"
#include "portus/json.hpp"

#include <optional>

namespace actio::platform {
// Integers up to 32 bits and floats become numbers, booleans booleans, json and jsonb their value. Everything
// else stays PostgreSQL's text: bigint and numeric keep their digits and timestamps their database form.
portus::Json columnJson(const std::optional<std::string>& value, std::uint32_t typeOid);
portus::Json tableRows(const portus::DbCommandResult& result);
// The characters a table name may have before it is quoted into SQL.
bool isTableName(std::string_view name);
// JSON.stringify(value, null, 2).
std::string prettyJson(const portus::Json& value);
}
