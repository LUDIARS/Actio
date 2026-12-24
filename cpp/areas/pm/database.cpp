// Domain: project-management
#include "database.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio::pm {
portus::DbConnection& Database::connection() {
    if (!lease_) {
        if (!services.pool) throw portus::DbDisconnected("database is not configured");
        lease_ = services.pool->acquire(deadline());
    }
    return *lease_;
}

void Database::transaction(const std::function<void()>& work) {
    portus::run_postgres_transaction(connection(), deadline(), {}, [&](portus::PostgresTransaction&) { work(); });
}
}
