// Domain: persistence
#pragma once
#include <chrono>
#include "../src/db/postgres_policy.hpp"
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
inline const auto postgres_policy = augur::post_only([](const db::PostgresPolicy& policy) {
    return policy.capacity == 10 && policy.acquire_timeout == std::chrono::seconds(10)
        && policy.statement_timeout == std::chrono::seconds(7) && policy.keepalive_idle == std::chrono::seconds(15);
});
}
