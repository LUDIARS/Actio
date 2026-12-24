// Domain: administration
// The script reader, and what a database in each state gets. argv[1] is cpp/sql.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>
#include "schema.hpp"

namespace {
namespace fs = std::filesystem;
using actio::admin::prepareDatabase;
using actio::admin::splitStatements;

void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }

template<class Work> std::string failure(Work&& work) {
    try { work(); } catch (const std::exception& error) { return error.what(); }
    return {};
}

// A database that only remembers what it was asked.
struct Database final : portus::DbConnection {
    bool recorded = false, tables = false;
    std::vector<portus::DbRow> versions;
    // Rows of check_schema.sql, before and after a change.
    std::vector<std::string> lacking, lackingAfter;
    std::string refuses;
    std::vector<std::string> log;

    bool did(std::string_view text) const { return std::ranges::any_of(log, [&](const auto& line) { return line.contains(text); }); }
    void begin(portus::DbDeadline) override { log.push_back("BEGIN"); }
    void commit(portus::DbDeadline) override { log.push_back("COMMIT"); }
    void rollback(portus::DbDeadline) override { log.push_back("ROLLBACK"); }

private:
    void execute(const portus::DbQuery& request, portus::DbDeadline, portus::DbResult& result) override {
        const std::string sql(request.sql);
        if (!refuses.empty() && sql.contains(refuses)) throw portus::DbRejected("refused", "42601");
        const auto one = [&](std::string_view value) { result.append({portus::DbText(value)}); };
        if (sql.contains("information_schema.tables")) {
            if (sql.contains("table_name = 'actio_schema_migrations'") ? recorded : tables || recorded) one("1");
        } else if (sql.starts_with("SELECT number, name")) {
            for (const auto& row : versions) result.append({portus::DbText(*row[0]), portus::DbText(*row[1])});
        } else if (sql.starts_with("CHECK")) {
            const bool changed = did("CREATE") || did("ALTER");
            for (const auto& line : changed ? lackingAfter : lacking) one(line);
        }
        log.push_back(sql + (request.params.empty() ? "" : " <- " + std::string(request.params[0].value_or(""))));
    }
};

struct Folder {
    fs::path path = fs::temp_directory_path() / "actio-admin-schema-test";
    Folder() {
        fs::remove_all(path);
        fs::create_directories(path / "migrations");
        write("check_schema.sql", "-- 説明; ここは文ではない\nCHECK;");
        write("schema.sql", "CREATE TABLE a (b text DEFAULT ';');\nCREATE TABLE c ();");
        write("migrations/0001_first.sql", "ALTER TABLE a ADD d text;");
        write("migrations/0002_second.sql", "ALTER TABLE a ADD e text; ALTER TABLE c ADD f text");
        write("migrations/README.md", "x");
    }
    ~Folder() { std::error_code ignored; fs::remove_all(path, ignored); }
    void write(const std::string& name, std::string_view text) const { std::ofstream(path / name, std::ios::binary) << text; }
};

const auto later = std::chrono::steady_clock::now() + std::chrono::hours(1);

void readsScripts(const fs::path& sql) {
    require(splitStatements("a;; b ';' \";\" 'it''s;' ;-- c;\n/* d; */ e") == std::vector<std::string>{"a", "b ';' \";\" 'it''s;'", "e"}, "quotes or comments were cut");
    require(splitStatements("f $$ a; b $$; g $x$ $$ ; $x$; h$1; i") == std::vector<std::string>{"f $$ a; b $$", "g $x$ $$ ; $x$", "h$1", "i"}, "a dollar-quoted body was cut");
    require(!failure([] { splitStatements("a '"); }).empty() && !failure([] { splitStatements("/* a"); }).empty(), "an open quote was accepted");
    std::ifstream file(sql / "schema.sql", std::ios::binary);
    const auto statements = splitStatements(std::string{std::istreambuf_iterator<char>(file), {}});
    require(statements.size() > 300 && std::ranges::all_of(statements, [](const auto& one) {
        return (one.starts_with("CREATE ") || one.starts_with("ALTER TABLE ")) && one.size() < portus::db_max_sql_bytes; }), "schema.sql reads differently");
    actio::admin::readMigrations(sql / "migrations");
}

void buildsAnEmptyDatabase(const Folder& folder) {
    Database db;
    const auto outcome = prepareDatabase(db, folder.path, true, later);
    require(outcome.problems.empty() && !outcome.recorded
        && outcome.applied == std::vector<std::string>{"schema.sql", "0001_first.sql", "0002_second.sql"}, "an empty database was not built");
    require(db.log.front() == "BEGIN" && db.log[1].contains("pg_advisory_xact_lock") && db.log.back() == "COMMIT"
        && db.did("ALTER TABLE c ADD f text") && db.did("VALUES ($1::integer, $2) <- 2"), "the steps differ");
    Database looked;
    require(prepareDatabase(looked, folder.path, false, later).applied.size() == 3 && !looked.did("CREATE") && looked.log.back() == "ROLLBACK", "a look changed the database");
}

void keepsAnExistingDatabase(const Folder& folder) {
    Database ready;
    ready.tables = true;
    const auto outcome = prepareDatabase(ready, folder.path, true, later);
    require(outcome.recorded && outcome.applied.size() == 2 && !ready.did("CREATE TABLE a (") && ready.did("VALUES (0, 'schema.sql')"), "an existing database was rebuilt");
    Database lacks;
    lacks.tables = true;
    lacks.lacking = {"表が無い x"};
    require(prepareDatabase(lacks, folder.path, true, later).problems == lacks.lacking && !lacks.did("CREATE") && !lacks.did("ALTER")
        && lacks.log.back() == "ROLLBACK", "an incomplete database was changed");
}

void continuesFromTheLastVersion(const Folder& folder) {
    Database db;
    db.recorded = true;
    db.versions = {{"0", "schema.sql"}, {"1", "0001_first.sql"}};
    require(prepareDatabase(db, folder.path, true, later).applied == std::vector<std::string>{"0002_second.sql"} && !db.did("ADD d"), "a change ran twice");
    Database newest;
    newest.recorded = true;
    newest.versions = {{"0", "schema.sql"}, {"1", "0001_first.sql"}, {"2", "0002_second.sql"}};
    newest.lacking = {"列が無い a"};
    require(prepareDatabase(newest, folder.path, false, later).problems == newest.lacking, "a damaged database looks ready");
    for (auto stranger : {std::vector<portus::DbRow>{{"0", "schema.sql"}, {"3", "0003_x.sql"}}, {{"0", "schema.sql"}, {"1", "0001_other.sql"}}}) {
        Database other;
        other.recorded = true;
        other.versions = std::move(stranger);
        require(!prepareDatabase(other, folder.path, true, later).problems.empty() && !other.did("ALTER"), "another checkout's database was changed");
    }
}

void undoesFailures(const Folder& folder) {
    Database db;
    db.refuses = "ADD e";
    require(failure([&] { prepareDatabase(db, folder.path, true, later); }) == "PostgreSQL refused (42601): ALTER TABLE a ADD e text"
        && db.log.back() == "ROLLBACK" && !db.did("COMMIT"), "a refused statement was kept");
    Database wrong;
    wrong.lackingAfter = {"型が違う"};
    require(!prepareDatabase(wrong, folder.path, true, later).problems.empty() && wrong.log.back() == "ROLLBACK", "an unusable result was kept");
    folder.write("migrations/0004_gap.sql", "x");
    require(!failure([&] { prepareDatabase(db, folder.path, true, later); }).empty(), "a missing number was accepted");
}
}

int main(int argc, char** argv) try {
    require(argc == 2, "usage: schema <cpp/sql>");
    readsScripts(argv[1]);
    const Folder folder;
    buildsAnEmptyDatabase(folder);
    keepsAnExistingDatabase(folder);
    continuesFromTheLastVersion(folder);
    undoesFailures(folder);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
