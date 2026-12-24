// Domain: persistence
#include "all_rows.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// PostgreSQL's cursor rules over numbered rows: a cursor lives in one transaction and returns each row once.
struct Table final : portus::DbConnection {
    explicit Table(std::size_t rows) : total(rows) {}
    std::size_t total, sent = 0;
    int commits = 0, rollbacks = 0, queries = 0;
    bool open = false, cursor = false, failFetch = false;

    void begin(portus::DbDeadline) override {
        if (open) throw std::logic_error("already active");
        open = true;
    }
    void commit(portus::DbDeadline) override { open = false; ++commits; }
    void rollback(portus::DbDeadline) override { open = cursor = false; ++rollbacks; }

private:
    void append(std::size_t count, portus::DbResult& result) {
        for (; count > 0 && sent < total; --count) result.append({std::to_string(sent++)});
    }
    void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
        ++queries;
        const auto sql = query.sql;
        if (sql.starts_with("SELECT id FROM t WHERE x = $1 LIMIT ")) {
            require(query.params.size() == 1 && query.params.front() == "v", "the short read lost its parameter");
            append(query.max_rows, result);
            sent = 0;
        } else if (sql.contains("set_config")) {
            require(open, "the setting would outlive the read");
            result.append({"1"});
        } else if (sql == "DECLARE actio_rows NO SCROLL CURSOR FOR SELECT id FROM t WHERE x = $1") {
            require(open && !cursor && query.params.size() == 1 && query.params.front() == "v", "wrong cursor");
            cursor = true;
        } else if (sql.starts_with("FETCH FORWARD ")) {
            require(cursor, "fetch without a cursor");
            if (failFetch && sent > 0) throw portus::DbTimeout("late");
            append(query.max_rows, result);
        } else if (sql == "CLOSE actio_rows") {
            require(cursor, "close without a cursor");
            cursor = false;
        } else {
            throw std::runtime_error("unexpected SQL: " + std::string(sql));
        }
    }
};
}

int main() try {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::hours(1);
    for (const std::size_t rows : {0, 1, 15, 16, 17, 32, 1024, 1025, 3000}) {
        for (const std::size_t batch : {actio::documentRows, actio::shortRows}) {
            for (const bool outer : {false, true}) {
                Table table(rows);
                table.open = outer;
                const auto all = actio::readAllRows(table, deadline, "SELECT id FROM t WHERE x = $1", {"v"}, batch);
                require(all.size() == rows, "rows were lost or repeated");
                for (std::size_t i = 0; i < rows; ++i) require(all[i].at(0) == std::to_string(i), "the order changed");
                require(!table.cursor && table.rollbacks == 0, "the cursor was left open");
                require(table.open == outer && table.commits == (!outer && rows >= batch), "the caller's transaction ended");
                require(rows >= batch || table.queries == 1, "a short list took more than one query");
            }
        }
    }
    Table broken(100);
    broken.failFetch = true;
    try {
        actio::readAllRows(broken, deadline, "SELECT id FROM t WHERE x = $1", {"v"});
        throw std::runtime_error("the failure was hidden");
    } catch (const portus::DbTimeout&) {
        require(!broken.open && broken.rollbacks == 1, "the failed read kept its transaction");
    }
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
