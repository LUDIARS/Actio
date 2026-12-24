// Domain: task-modules
#pragma once
#include "portus/db.hpp"

namespace actio {
// Acquire the table write lock before row locks. Phase transitions lock the same table.
// Call it inside portus::run_postgres_transaction so the lock is held until COMMIT or ROLLBACK.
inline void lockTaskWrites(portus::DbConnection& connection, portus::DbDeadline deadline) {
    connection.query({"LOCK TABLE tasks IN ROW EXCLUSIVE MODE", {}, 0}, deadline);
}
}
