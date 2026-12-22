#include "loop.hpp"

namespace actio::sprint {
namespace {
constexpr std::string_view loopColumns = R"sql(id, team_id AS "teamId", sprint_id AS "sprintId", client_id AS "clientId",
    status, revision, cycle, stalled_after_minutes AS "stalledAfterMinutes", next_sprint_id AS "nextSprintId",
    claim_id AS "claimId", task_id AS "taskId", claimed_at AS "claimedAt", warning)sql";
}

std::optional<portus::Json> findLoop(Gate& gate, std::string_view team) {
    return gate.one("SELECT " + std::string(loopColumns) + " FROM autonomous_sprint_runs WHERE team_id = $1",
                    {std::string(team)});
}
}
