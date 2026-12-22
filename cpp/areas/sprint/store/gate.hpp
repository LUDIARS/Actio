#pragma once
// Node's GateDatabase: one transaction per operation, with the locks taken first.
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "actio/area.hpp"
#include "planning_scope.hpp"
#include "portus/postgres_transaction.hpp"
#include "write_input.hpp"

namespace actio::sprint {
// Node's PlanningError: a rule refused the operation, and the message is safe to show.
class PlanError : public WriteError {
public:
    PlanError(const std::string& message, int status = 409) : WriteError(message, status) {}
};

using Args = std::vector<std::optional<std::string>>;

// Statements inside one gate transaction.
class Gate {
public:
    Gate(portus::DbConnection& connection, portus::DbDeadline deadline)
        : connection_(connection), deadline_(deadline) {}

    // Rows of a SELECT without its lock clause, as objects keyed by column name. The lock goes to `lock`.
    std::optional<portus::Json> one(std::string_view select, const Args& args, std::string_view lock = {});
    // Read page by page, so `select` needs an ORDER BY that names every row once.
    std::vector<portus::Json> all(std::string_view select, const Args& args, std::string_view lock = {});
    // Rows changed by a statement that ends in RETURNING, or none.
    bool changed(std::string_view statement, const Args& args);
    void run(std::string_view statement, const Args& args);

private:
    std::vector<portus::DbRow> query(std::string_view sql, const Args& args, std::size_t rows);
    portus::DbConnection& connection_;
    const portus::DbDeadline deadline_;
};

// `scopes` are team IDs or Node's fixed keys. Never call outbound HTTP inside `work`.
template<class Work>
auto transact(Call& call, std::vector<std::string> scopes, TaskLock tasks, Work work) {
    auto& connection = call.db();
    return portus::run_postgres_transaction(connection, call.deadline, {}, [&](portus::PostgresTransaction&) {
        lockPlanScopes(connection, call.deadline, scopes, tasks);
        Gate gate(connection, call.deadline);
        return work(gate);
    });
}

// A nullable text field of a row or an input, ready to bind.
inline std::optional<std::string> nullable(const portus::Json& value) {
    if (value.is_null()) return std::nullopt;
    return value.is_string() ? value.as_string() : value.dump();
}
}
