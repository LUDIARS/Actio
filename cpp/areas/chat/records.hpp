// Domain: chat-integration
#pragma once
// task_chat_records: one JSON body per (team, kind, id). Node reads the same rows during a rollback, so the
// bodies keep Node's keys and order. Every operation, reads included, runs in a transaction that holds the
// planning lock of its scope, as Node's GateDatabase does.
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "actio/area.hpp"
#include "errors.hpp"
#include "planning_scope.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio::chat {
// Statements inside one transaction.
class Tx {
public:
    Tx(portus::DbConnection& connection, portus::DbDeadline deadline) : connection_(connection), deadline_(deadline) {}

    // Text with an embedded NUL is refused, because the driver would cut it off there.
    std::vector<portus::DbRow> query(std::string_view sql, std::vector<portus::DbText> params, std::size_t maxRows = 1);
    // Every row of a SELECT without a LIMIT.
    std::vector<portus::DbRow> queryAll(std::string_view sql, std::vector<portus::DbText> params);
    void run(std::string_view sql, std::vector<portus::DbText> params) { query(sql, std::move(params), 0); }

    // Null when the row does not exist.
    portus::Json get(std::string_view team, std::string_view kind, std::string_view id);
    void put(std::string_view team, std::string_view kind, std::string_view id, const portus::Json& value,
             std::int64_t now, std::string_view state = "saved", double revision = 1);
    // Every row of one kind in id order.
    std::vector<portus::Json> all(std::string_view team, std::string_view kind);
    // Newest first, at most 200.
    std::vector<portus::Json> newest(std::string_view team, std::string_view kind, std::size_t limit = 100);

private:
    portus::DbConnection& connection_;
    const portus::DbDeadline deadline_;
};

class Records {
public:
    // A request: its own lease and deadline.
    explicit Records(Call& request) : request_(&request), services_(request.services) {}
    // Periodic work: a lease and a deadline of its own for each transaction, so no lease is held over HTTP.
    explicit Records(Services& services) : services_(services) {}

    template <class Work>
    auto transaction(std::string_view scope, Work&& work, TaskLock tasks = TaskLock::None) {
        const auto run = [&](portus::DbConnection& connection, portus::DbDeadline deadline) {
            return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
                lockPlanScopes(connection, deadline, {std::string(scope)}, tasks);
                Tx tx(connection, deadline);
                return work(tx);
            });
        };
        if (request_) return run(request_->db(), request_->deadline);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        const auto lease = acquire(deadline);
        return run(*lease, deadline);
    }

    portus::Json get(std::string_view team, std::string_view kind, std::string_view id);
    std::vector<portus::Json> newest(std::string_view team, std::string_view kind, std::size_t limit = 100);
    std::vector<portus::Json> allForTeam(std::string_view team, std::string_view kind);
    void save(std::string_view team, std::string_view kind, std::string_view id, const portus::Json& value,
              std::int64_t now, std::string_view state = "saved");
    // Every connection of every team, in (team, platform) order.
    std::vector<portus::Json> connections();
    // One team's rows under the catalog lock, so reading them does not wait for that team's planning writes.
    std::vector<portus::Json> catalog(std::string_view team, std::string_view kind);

    // A lost lease stops a worker before its next external operation.
    bool lease(std::string_view owner, std::int64_t now, std::int64_t duration);
    void releaseLease(std::string_view owner);
    // For a failed request: on a new connection with its own deadline, because either may be what failed.
    void abandonLease(std::string_view owner);

    Services& services() const { return services_; }

private:
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline deadline);
    Call* request_ = nullptr;
    Services& services_;
};

struct Lease { std::string owner, expiresAt; };
// Whether `owner` may take or renew the runtime lease at `now` (an ISO time).
bool leaseAvailable(const Lease& current, std::string_view owner, std::string_view now);
// 409 unless the caller saw the latest revision.
void requireRevision(double actual, double expected);
}
