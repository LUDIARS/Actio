// Domain: planning-support
#include "rows.hpp"

namespace actio::plansupport {
using portus::Json;

std::optional<std::string> delegationIn(const Json& runId) {
    if (!runId.is_string() || !runId.as_string().starts_with(delegationMark)) return std::nullopt;
    return runId.as_string().substr(delegationMark.size());
}

std::vector<Delegated> openDelegations(const Sql& sql) {
    std::vector<Delegated> open;
    const auto rows = sql.documents(R"sql(SELECT json_build_object('id', id, 'teamId', team_id, 'projectId', project_id, 'actorId', actor_id,
        'state', state, 'runId', run_id, 'taskIds', task_ids) FROM terpsichore_runs
        WHERE state IN ('submitting', 'running', 'unknown') AND starts_with(run_id, 'delegation:') ORDER BY created_at, id)sql", {});
    for (const auto& row : rows.items())
        open.push_back({row.at("id").as_string(), row.at("teamId").as_string(), row.at("projectId").as_string(),
                        row.at("actorId").as_string(), row.at("state").as_string(), delegationIn(row.at("runId")).value_or(""),
                        Json::parse(row.at("taskIds").as_string()).items().size()});
    return open;
}

void observeExecution(const Sql& sql, const std::string& id, const std::optional<std::string>& run, const std::string& state) {
    sql.run("UPDATE terpsichore_runs SET run_id = $1, state = $2 WHERE id = $3 AND state IN ('submitting', 'running', 'unknown')",
        {run, state, id});
}
}
