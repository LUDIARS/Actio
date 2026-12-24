// Domain: persistence
#include "actio/postgres.hpp"
#include <utility>
#include "portus/env.hpp"
#include "portus/postgres.hpp"
#include "postgres_policy.hpp"

namespace actio {
std::unique_ptr<portus::DbPool> makePostgresPool(std::string database_url) {
    // Portus rejects a URL that is not a bounded postgres:// or postgresql:// URI with std::invalid_argument.
    return std::make_unique<portus::PostgresPool>(std::move(database_url), db::postgresPolicy());
}

std::unique_ptr<portus::DbPool> makeInjectedPostgresPool() {
    return makePostgresPool(portus::get_env("DATABASE_URL"));
}
}
