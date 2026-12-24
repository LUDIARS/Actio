// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio::plansupport {
using Args = std::vector<std::optional<std::string>>;

// One connection and deadline, with parameters that own their text.
class Sql {
public:
    Sql(portus::DbConnection& connection, portus::DbDeadline deadline) : connection_(connection), deadline_(deadline) {}

    // Every row of a SELECT without a LIMIT.
    std::vector<portus::DbRow> rows(std::string_view select, const Args& args) const;
    std::optional<portus::DbRow> row(std::string_view sql, const Args& args) const;
    void run(std::string_view sql, const Args& args) const { query(sql, args, 0); }
    // The same for a SELECT of one JSON column.
    portus::Json documents(std::string_view select, const Args& args) const;
    // SELECT * as Node's postgres.js client returns it: columns in table order, timestamps as PostgreSQL text.
    std::optional<portus::Json> record(std::string_view sql, const Args& args) const;

    // `work` receives this Sql inside one transaction that holds the team's planning lock.
    template<class Work>
    auto plan(std::string_view team, bool lockTasks, Work&& work) const {
        return portus::run_postgres_transaction(connection_, deadline_, {}, [&](portus::PostgresTransaction&) {
            lockPlan(team, lockTasks);
            return work(*this);
        });
    }

private:
    std::vector<portus::DbRow> query(std::string_view sql, const Args& args, std::size_t limit) const;
    void lockPlan(std::string_view team, bool lockTasks) const;
    portus::DbConnection& connection_;
    portus::DbDeadline deadline_;
};
}
