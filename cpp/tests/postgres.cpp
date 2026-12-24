// Domain: persistence
// Actio's side of the PostgreSQL layer: its policy (contract C-29) and the pool factory over portus::postgres.
// Row copying, wire handling and pool internals are tested in Portus (portus_postgres_tests).
#include "actio/postgres.hpp"
#include <chrono>
#include <stdexcept>
#include "postgres_policy.hpp"

namespace {
bool actioPolicy() {
    using namespace std::chrono_literals;
    const auto policy = actio::db::postgresPolicy();
    return policy.capacity == 10 && policy.acquire_timeout == 10s && policy.statement_timeout == 7s
        && policy.keepalive_idle == 15s && policy.idle_timeout == 30s
        // Connecting may use the whole acquire budget and no application_name is sent, as before the move.
        && policy.connect_timeout == policy.acquire_timeout && policy.application_name.empty();
}

bool expiredAcquisition() {
    try {
        auto pool = actio::makePostgresPool("postgresql://unused.invalid/actio");
        pool->acquire(std::chrono::steady_clock::now());
    } catch (const portus::DbTimeout&) {
        return true;
    }
    return false;
}

bool invalidConfiguration() {
    try {
        actio::makePostgresPool("");
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}
}

int main() {
    return actioPolicy() && expiredAcquisition() && invalidConfiguration() ? 0 : 1;
}
