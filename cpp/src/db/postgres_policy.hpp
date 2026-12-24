// Domain: persistence
#pragma once
#include "portus/postgres.hpp"

namespace actio::db {
// The connection layer lives in Portus. Actio keeps only its own limits (contract C-29).
using PostgresPolicy = portus::PostgresPolicy;

// Match the production limits of the existing Actio PostgreSQL adapter.
PostgresPolicy postgresPolicy();
}
