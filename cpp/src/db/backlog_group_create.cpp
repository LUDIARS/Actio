// Domain: sprint-human-gates
#include "backlog_group_create.hpp"
#include <functional>
#include <map>
#include "backlog_rows.hpp"
#include "planning_lock.hpp"
#include "planning_unicode.hpp"
#include "portus/id.hpp"
#include "portus/postgres_transaction.hpp"
#include "task_write_lock.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:51faad51 */
#include "../../contracts/backlog_group_create_contract.hpp" /* augur-inject:contract-predicate:58f8a7e4 */

namespace actio {
namespace {
using portus::Json;

std::string readLabel(const Json& input, std::string_view field, std::size_t limit) {
    const auto& value = input.at(field);
    if (!validString(value)) throw WriteError(std::string(field) + " must be a string");
    const auto label = trimPlanningInput(value.as_string());
    if (label.empty() || utf16Length(label) > limit) throw WriteError(std::string(field) + " has invalid length");
    return label;
}

using Snapshots = std::map<std::string, std::string, std::less<>>;

Snapshots readSnapshots(const Json& input) {
    const auto& tasks = input.at("tasks");
    if (!input.is_object() || input.members().size() != 3 || !tasks.is_array()
        || tasks.items().size() < 2 || tasks.items().size() > 200)
        throw WriteError("name, reason and 2 to 200 task snapshots are required");
    Snapshots snapshots;
    for (const auto& task : tasks.items()) {
        const auto& id = task.at("id");
        const auto& fingerprint = task.at("fingerprint");
        if (!task.is_object() || task.members().size() != 2 || !validString(id) || !validString(fingerprint)
            || id.as_string().empty() || fingerprint.as_string().empty())
            throw WriteError("Each task snapshot requires an id and fingerprint");
        if (!snapshots.emplace(id.as_string(), fingerprint.as_string()).second)
            throw WriteError("タスクが重複しています");
    }
    return snapshots;
}

void verifySnapshots(const Json& current, const Snapshots& snapshots) {
    const auto& rows = current.items();
    const auto stale = [] { return WriteError("対象タスクが変更されています。再読み込みしてください", 409); };
    if (rows.size() != snapshots.size()) throw stale();
    for (const auto& task : rows) {
        if (task.at("fingerprint").as_string() != snapshots.at(task.at("id").as_string())) throw stale();
    }
    const auto& project = rows.front().at("projectId");
    for (const auto& task : rows) {
        if (task.at("projectId") != project) throw WriteError("同じプロジェクトのタスクを選んでください");
    }
}
}

std::string createBacklogGroup(portus::DbConnection& connection, portus::DbDeadline deadline,
                               std::string_view actor, std::string_view team, const portus::Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-80", "517ee458", "src/db/backlog_group_create.cpp:59"}, actio::contracts::backlog_group_create, [&]() -> std::string { /* augur-inject:contract-wrap:517ee458 */
    const auto snapshots = readSnapshots(input);
    const auto name = readLabel(input, "name", 200);
    const auto reason = readLabel(input, "reason", 2000);
    auto ids = Json::array();
    for (const auto& snapshot : snapshots) ids.push_back(snapshot.first);
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        lockTeamPlan(connection, deadline, team);
        lockTaskWrites(connection, deadline);
        verifySnapshots(lockBacklogRows(connection, deadline, team, ids), snapshots);
        const auto id = portus::uuidv4();
        connection.query({R"sql(
            INSERT INTO backlog_groups(id, team_id, name, reason, created_by, created_at)
            VALUES ($1, $2, $3, $4, $5, now())
            )sql", {id, team, name, reason, actor}, 0}, deadline);
        const auto selected = ids.dump();
        connection.query({R"sql(
            INSERT INTO backlog_placements(task_id, group_id)
            SELECT value, $2 FROM jsonb_array_elements_text($1::jsonb)
            ON CONFLICT(task_id) DO UPDATE SET group_id = excluded.group_id
            )sql", {selected, id}, 0}, deadline);
        return id;
    });
}, connection, deadline, actor, team, input); /* augur-inject:contract-end:517ee458 */ }
}
