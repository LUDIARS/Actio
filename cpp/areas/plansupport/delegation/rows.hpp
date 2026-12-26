// Domain: planning-support
#pragma once
// The batches in terpsichore_runs that went to Concordia over the service link. Their run_id is `delegation:` and, once
// Concordia has taken the batch, its id. The mark is written before the first send, so no batch goes both ways.
#include <optional>
#include <string>
#include "../store/sql.hpp"

namespace actio::plansupport {
struct Delegated {
    std::string execution, team, project, actor, state;
    std::string id;  // Empty until Concordia's answer has arrived
    std::size_t tasks = 0;
};

inline constexpr std::string_view delegationMark = "delegation:";
// Nothing for a run of the HTTP way, otherwise the id, which may be empty.
std::optional<std::string> delegationIn(const portus::Json& runId);

std::vector<Delegated> openDelegations(const Sql& sql);
// Stores what is known of an open batch. A batch that has ended stays as it is.
void observeExecution(const Sql& sql, const std::string& id, const std::optional<std::string>& run, const std::string& state);
}
