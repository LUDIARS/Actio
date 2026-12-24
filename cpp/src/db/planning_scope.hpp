// Domain: sprint-human-gates
#pragma once
#include <algorithm>
#include <string>
#include <vector>
#include "portus/db.hpp"

namespace actio {
enum class TaskLock { None, Exclusive };

// The locks Node's PlanningPostgres.transaction and GateDatabase take, in the same order: one advisory lock per
// distinct scope in ascending order, then the task table. A scope is a team ID or a fixed key such as
// "chat-runtime". Unlike lockTeamPlan it does not check team_refs. Call it first inside
// portus::run_postgres_transaction.
inline void lockPlanScopes(portus::DbConnection& connection, portus::DbDeadline deadline,
                           std::vector<std::string> scopes, TaskLock tasks) {
    std::ranges::sort(scopes);
    scopes.erase(std::unique(scopes.begin(), scopes.end()), scopes.end());
    for (const auto& scope : scopes) {
        const auto key = "actio-planning:" + scope;
        connection.query({"SELECT pg_advisory_xact_lock(hashtextextended($1, 0))", {key}, 1}, deadline);
    }
    if (tasks == TaskLock::Exclusive)
        connection.query({"LOCK TABLE tasks IN SHARE ROW EXCLUSIVE MODE", {}, 0}, deadline);
}
}
