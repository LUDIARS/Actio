// Domain: team-management
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::team {
struct ProjectTeamPlan {
    std::string teamId;
    // Null when the team has not been synced.
    portus::Json teamName;
    portus::Json sprints;
    // The team's backlog lane.
    portus::Json tasks;
};
// Counts, sprint names, goals and dates for one Concordia project. No task text, person or task id leaves here.
portus::Json summarizeProjectSprints(std::string_view project, const std::vector<ProjectTeamPlan>& teams, std::int64_t nowMs);
// Null for an unknown code and for one Concordia no longer lists.
portus::Json readProjectSprints(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view code,
                                std::int64_t nowMs);
}
