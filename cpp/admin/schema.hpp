// Domain: administration
#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "portus/db.hpp"

namespace actio::admin {
// Cuts a script at the semicolons outside quotes, comments and dollar-quoted bodies.
std::vector<std::string> splitStatements(std::string_view script);

struct Migration { int number; std::string name, script; };
// The files NNNN_name.sql in order. Throws when a number repeats, is missing or a file has another name.
std::vector<Migration> readMigrations(const std::filesystem::path& folder);

// What the connected database lacks, one line each, from sql/check_schema.sql. Reads only.
std::vector<std::string> schemaProblems(portus::DbConnection& db, const std::filesystem::path& sql, portus::DbDeadline deadline);

struct Outcome {
    // Empty when the database is ready. Otherwise nothing was changed.
    std::vector<std::string> problems;
    // What was done, in order: "schema.sql", "0001_name.sql". An existing database is recorded, not rebuilt.
    std::vector<std::string> applied;
    bool recorded = false;
};
// Brings the database to the newest version in one transaction. With apply == false it only reports: `applied` then
// lists what would run.
Outcome prepareDatabase(portus::DbConnection& db, const std::filesystem::path& sql, bool apply, portus::DbDeadline deadline);
}
