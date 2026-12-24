// Domain: team-management
#pragma once
// The team and project caches Actio keeps of Concordia. Every result is reported, never thrown, so one failure
// leaves the cached rows in place until the next run.
#include <optional>
#include <string>
#include <vector>
#include "actio/area.hpp"

namespace actio::team {
struct CcTeam {
    std::string id, slug, name;
    // Concordia's settings with only opaque repository ids; repository addresses are dropped.
    portus::Json ccSettings;
};
// Nothing for headquarters, otherwise the subsidiary's id.
using Scope = std::optional<std::string>;
struct ScopeResult {
    Scope scope;
    std::size_t synced = 0;
    // Empty on success, otherwise unreachable, malformed or persistence.
    std::string failure;
};

// The teams of GET /v1/teams, or nothing when any team has an unexpected shape.
std::optional<std::vector<CcTeam>> parseCcTeams(const portus::Json& payload);
// Headquarters and each id in ACTIO_CC_SUBSIDIARY_IDS once.
std::vector<Scope> configuredScopes(const Services& services);
// Read and store each scope on its own; a failing one does not stop the others.
std::vector<ScopeResult> syncTeamScopes(Call& call, const std::string& base, const std::vector<Scope>& scopes);

struct ProjectSync {
    std::size_t synced = 0;
    std::uint64_t renamedTasks = 0;
    std::uint64_t boundTasks = 0;
    std::string failure;
};
ProjectSync syncProjects(Call& call, const std::string& base);

// The team-sync job: teams first, because a project's membership presumes them.
void runTeamSync(Call& call);
}
