// Domain: team-management
#pragma once
// What Concordia's project list changes, without touching the database (Node's cc-project-parse and cc-project-plan).
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "portus/json.hpp"

namespace actio::team {
struct CcProject {
    std::string code;
    std::string name;
    std::vector<std::string> teamIds;
    // Retired codes of the same project. Optional in Concordia's answer.
    std::vector<std::string> renamedFrom;
};
struct ProjectRename { std::string from, to; };
struct ProjectBinding { std::string code, teamId; };
using ProjectTeams = std::map<std::string, std::vector<std::string>>;

// The projects of GET /v1/project-codes/admin, or nothing when any entry has an unexpected shape.
// repo_origin and repo_path are dropped here.
std::optional<std::vector<CcProject>> parseCcProjects(const portus::Json& payload);
// Tasks of a retired code follow the first project that claims it. A code still registered keeps its tasks.
std::vector<ProjectRename> planProjectRenames(const std::vector<CcProject>& projects);
// Team-less tasks follow a project whose teams changed to exactly one. `previous` holds the stored team_ids.
std::vector<ProjectBinding> planTeamBindings(const std::vector<CcProject>& projects, const ProjectTeams& previous);
}
