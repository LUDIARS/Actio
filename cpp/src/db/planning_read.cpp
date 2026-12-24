// Domain: sprint-human-gates
#include "planning_read.hpp"
#include <tuple>
#include "backlog_rows.hpp"
#include "backlog_suggestions.hpp"
#include "json_query.hpp"
#include "sprint_impact.hpp"
#include "sprint_projection.hpp"
#include "portus/postgres_transaction.hpp"

namespace actio {
std::string readPlanning(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view team) {
    // Hold one read snapshot across pages. Compute the response after releasing it.
    auto [tasks, groups, sprints] = portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        connection.query({"SET TRANSACTION ISOLATION LEVEL REPEATABLE READ, READ ONLY", {}, 0}, deadline);
        return std::tuple{
            listBacklogRows(connection, deadline, team),
            queryJsonRows(connection, deadline, R"sql(
                SELECT json_build_object('id', id, 'name', name, 'reason', reason) FROM backlog_groups
                WHERE team_id = $1 ORDER BY created_at, id
                )sql", {team}),
            queryJsonRows(connection, deadline, "SELECT " + std::string(sprintDocument)
                + " FROM sprints WHERE team_id = $1 ORDER BY starts_on, id", {team})};
    });
    auto withImpact = portus::Json::array();
    for (const auto& sprint : sprints.items()) {
        auto document = sprint;
        document.set("impact", planningSprintImpact(sprint, tasks));
        withImpact.push_back(std::move(document));
    }
    const auto suggestions = backlogSuggestionsJson(tasks, suggestBacklogGroups(tasks));
    // The suggestion serializer also supports Node's JSON escapes for split surrogate pairs.
    return R"({"tasks":)" + tasks.dump() + R"(,"groups":)" + groups.dump()
        + R"(,"suggestions":)" + suggestions + R"(,"sprints":)" + withImpact.dump() + '}';
}
}
