// Domain: administration
#include "schema.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include "actio/numeric.hpp"
#include "portus/util.hpp"

namespace actio::admin {
namespace {
namespace fs = std::filesystem;
// Any constant works, as long as only this tool uses it. Two deployments must not build the same tables at once.
constexpr const char* lock = "SELECT pg_advisory_xact_lock(7239415501)";
constexpr const char* history = "actio_schema_migrations";

std::string readScript(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), {}};
    if (!file.is_open() || file.bad()) throw std::runtime_error("cannot read " + path.filename().string());
    return text;
}

bool isWord(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || static_cast<unsigned char>(c) >= 0x80; }

// The position after the token that starts at `at`, when that token may hold a semicolon.
std::size_t skipQuoted(std::string_view text, std::size_t at) {
    const auto past = [&](std::string_view end, std::size_t from) {
        const auto found = text.find(end, from);
        if (found == std::string_view::npos) throw std::runtime_error("an SQL script ends inside a quote or a comment");
        return found + end.size();
    };
    if (text[at] == '\'' || text[at] == '"') {
        // A doubled quote reads as two tokens in a row, which skips the same characters.
        return past(text.substr(at, 1), at + 1);
    }
    if (text.substr(at, 2) == "--") {
        const auto end = text.find('\n', at);
        return end == std::string_view::npos ? text.size() : end + 1;
    }
    if (text.substr(at, 2) == "/*") return past("*/", at + 2);
    if (text[at] == '$' && (at == 0 || !isWord(text[at - 1]))) {
        auto end = at + 1;
        while (end < text.size() && isWord(text[end])) ++end;
        if (end < text.size() && text[end] == '$') return past(text.substr(at, end + 1 - at), end + 1);
    }
    return at;
}

std::vector<portus::DbRow> run(portus::DbConnection& db, std::string_view statement, portus::DbDeadline deadline) {
    return db.query({statement, {}, portus::db_max_rows}, deadline);
}

void runScript(portus::DbConnection& db, const std::string& script, portus::DbDeadline deadline) {
    for (const auto& statement : splitStatements(script)) {
        try {
            run(db, statement, deadline);
        } catch (const portus::DbRejected& refused) {
            // The scripts are ours, so quoting one tells nobody's secret.
            throw std::runtime_error("PostgreSQL refused (" + std::string(refused.sqlstate()) + "): " + statement.substr(0, 200));
        }
    }
}

bool present(portus::DbConnection& db, std::string_view condition, portus::DbDeadline deadline) {
    return !run(db, "SELECT 1 FROM information_schema.tables WHERE table_schema = 'public'" + std::string(condition) + " LIMIT 1", deadline).empty();
}
}

std::vector<std::string> splitStatements(std::string_view script) {
    std::vector<std::string> statements;
    std::string current;
    const auto finish = [&] {
        if (const auto text = portus::trim(current); !text.empty()) statements.emplace_back(text);
        current.clear();
    };
    for (std::size_t at = 0; at < script.size();) {
        const auto next = skipQuoted(script, at);
        const bool comment = script.substr(at, 2) == "--" || script.substr(at, 2) == "/*";
        if (next != at) {
            // A comment still separates the words around it.
            current += comment ? std::string_view(" ") : script.substr(at, next - at);
            at = next;
        } else if (script[at] == ';') {
            finish();
            ++at;
        } else {
            current += script[at++];
        }
    }
    finish();
    return statements;
}

std::vector<Migration> readMigrations(const fs::path& folder) {
    std::vector<Migration> found;
    for (const auto& entry : fs::directory_iterator(folder)) {
        const auto name = entry.path().filename().string();
        if (entry.path().extension() != ".sql") continue;
        if (name.size() < 10 || name[4] != '_' || name.find_first_not_of("0123456789") != 4)
            throw std::runtime_error("a migration is named NNNN_name.sql: " + name);
        found.push_back({actio::requireNumber<int>(std::string_view(name).substr(0, 4)), name, readScript(entry.path())});
    }
    std::ranges::sort(found, {}, &Migration::number);
    for (std::size_t i = 0; i < found.size(); ++i)
        if (found[i].number != static_cast<int>(i) + 1) throw std::runtime_error("migration numbers must follow each other: " + found[i].name);
    return found;
}

std::vector<std::string> schemaProblems(portus::DbConnection& db, const fs::path& sql, portus::DbDeadline deadline) {
    const auto statements = splitStatements(readScript(sql / "check_schema.sql"));
    if (statements.size() != 1) throw std::runtime_error("check_schema.sql must hold one query");
    std::vector<std::string> problems;
    for (const auto& row : run(db, statements.front(), deadline)) {
        std::string line;
        for (const auto& value : row) if (value && !value->empty()) line += (line.empty() ? "" : " ") + *value;
        problems.push_back(std::move(line));
    }
    return problems;
}

Outcome prepareDatabase(portus::DbConnection& db, const fs::path& sql, bool apply, portus::DbDeadline deadline) {
    const auto migrations = readMigrations(sql / "migrations");
    Outcome outcome;
    db.begin(deadline);
    const auto work = [&] {
        run(db, lock, deadline);
        const bool known = present(db, std::string(" AND table_name = '") + history + "'", deadline);
        const bool empty = !known && !present(db, "", deadline);
        int version = 0;
        if (known) {
            for (const auto& row : run(db, "SELECT number, name FROM actio_schema_migrations ORDER BY number", deadline)) {
                const int number = actio::requireNumber<int>(row.at(0).value());
                version = std::max(version, number);
                // Another name under a used number means this checkout is not the one that built the database.
                if (number > 0 && (std::cmp_greater(number, migrations.size()) || migrations[number - 1].name != row.at(1)))
                    outcome.problems.push_back("この版が知らない変更が流れている: " + row.at(1).value_or(""));
            }
        } else if (!empty) {
            outcome.problems = schemaProblems(db, sql, deadline);
            outcome.recorded = outcome.problems.empty();
        }
        if (!outcome.problems.empty()) return;
        if (empty) outcome.applied.push_back("schema.sql");
        for (const auto& migration : migrations) if (migration.number > version) outcome.applied.push_back(migration.name);
        if (!apply) {
            if (known && outcome.applied.empty()) outcome.problems = schemaProblems(db, sql, deadline);
            return;
        }
        if (empty) runScript(db, readScript(sql / "schema.sql"), deadline);
        if (!known) {
            run(db, "CREATE TABLE actio_schema_migrations (number integer PRIMARY KEY, name text NOT NULL, applied_at timestamptz NOT NULL DEFAULT now())", deadline);
            run(db, "INSERT INTO actio_schema_migrations(number, name) VALUES (0, 'schema.sql')", deadline);
        }
        for (const auto& migration : migrations) {
            if (migration.number <= version) continue;
            runScript(db, migration.script, deadline);
            const auto number = std::to_string(migration.number);
            db.query({"INSERT INTO actio_schema_migrations(number, name) VALUES ($1::integer, $2)", {number, migration.name}, 1}, deadline);
        }
        // The whole point: never leave a database the server cannot use.
        outcome.problems = schemaProblems(db, sql, deadline);
    };
    try {
        work();
        if (apply && outcome.problems.empty()) db.commit(deadline);
        else db.rollback(deadline);
    } catch (...) {
        try { db.rollback(deadline); } catch (const std::exception&) { /* the first failure is the one to report */ }
        throw;
    }
    return outcome;
}
}
