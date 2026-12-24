// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include "../store/sql.hpp"

namespace actio::plansupport {
// The team's backlog and sprints as the assessment reads them.
struct TeamPlan { portus::Json tasks, sprints; };
TeamPlan readTeamPlan(portus::DbConnection& connection, portus::DbDeadline deadline, const std::string& team);

// {revision, input, updatedAt} of one scope, or null. The scope key is JSON.stringify([projectId, sprintId]).
portus::Json loadGuidance(const Sql& sql, const std::string& team, const portus::Json& project, const portus::Json& sprint);
// Revision 0 creates the plan; any other revision must still be the stored one. Refuses with 409 otherwise.
portus::Json saveGuidance(const Sql& sql, const std::string& team, const std::string& actor, const portus::Json& input,
                          const portus::Json& revision, std::int64_t now);

// The sprint the team's autonomous loop owns, or null.
portus::Json autonomousSprint(const Sql& sql, const std::string& team);

// ExecutionRecord: {id, teamId, projectId, state, runId, createdAt, taskIds}, or null.
portus::Json latestExecution(const Sql& sql, const std::string& team, const std::string& project);
// Persists the intent before Concordia is called. Refuses with 409 while another batch of the project is open.
portus::Json reserveExecution(const Sql& sql, const std::string& team, const std::string& actor, const portus::Json& manifest,
                              std::int64_t now);
portus::Json executionManifest(const Sql& sql, const std::string& team, const std::string& id);
void observeExecution(const Sql& sql, const std::string& id, const std::optional<std::string>& run, const std::string& state);
}
