#pragma once
#include "actio/area.hpp"
#include "portus/db.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio::collab {
// The call's lease and deadline, as every query needs them together.
struct Session {
    portus::DbConnection& connection;
    portus::DbDeadline deadline;

    std::vector<portus::DbRow> query(std::string_view sql, std::vector<portus::DbText> params,
                                     std::size_t rows = 1) const {
        return connection.query({sql, std::move(params), rows}, deadline);
    }
};
inline Session session(Call& call) { return {call.db(), call.deadline}; }

// Run work(Session) between BEGIN and COMMIT on the call's lease.
template<class Work>
auto inTransaction(Call& call, Work work) {
    return portus::run_postgres_transaction(call.db(), call.deadline, {}, [&](portus::PostgresTransaction&) {
        return work(session(call));
    });
}
}
