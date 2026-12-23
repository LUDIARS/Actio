#pragma once
// Sends the requests of one record to the C++ backend and compares everything it did with what the record holds.
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::replay {
struct Outcome {
    int requests = 0;
    // One entry per place that differs: its name and the differences below it.
    std::vector<std::string> wrong;
    // What came instead, at its place in the record: {"steps", "3", "expect"}.
    std::vector<std::pair<std::vector<std::string>, portus::Json>> found;
};

struct Surroundings {
    std::filesystem::path program;
    // An empty folder of its own for the backend's files.
    std::filesystem::path folder;
    // A database that already has the tables and the record's rows.
    std::string databaseUrl;
    portus::DbConnection& db;
};

Outcome play(const portus::Json& record, const Surroundings& around);

// The record with `found` in its place, written one request a line as scripts/cpp-parity/record.mjs does.
std::string rewrite(portus::Json record, const Outcome& outcome);
}
