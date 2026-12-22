#pragma once
#include "actio/area.hpp"
#include "groups.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio::collab {
inline Session session(Call& call) { return {call.db(), call.deadline}; }

// Run work(Session) between BEGIN and COMMIT on the call's lease.
template<class Work>
auto inTransaction(Call& call, Work work) {
    return portus::run_postgres_transaction(call.db(), call.deadline, {}, [&](portus::PostgresTransaction&) {
        return work(session(call));
    });
}
}
