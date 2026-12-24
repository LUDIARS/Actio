// Domain: autonomous-sprint
#pragma once
// Node's AutonomousSprintControl and AutonomousSprintRunner.
#include "../../autonomous/breaker.hpp"
#include "../../autonomous/loop.hpp"
#include "step.hpp"

namespace actio::sprint {
struct Operator {
    std::string id;
    bool admin;
};

// The loop with its phase and progress, or null when the team has none. With `client` it also lists the tasks, and a
// loop of another client is a 404.
portus::Json readLoop(Call& call, const std::string& team, const std::optional<std::string>& client = std::nullopt);
void enrollLoop(Call& call, const std::string& team, const std::string& sprint, const std::string& client,
                double stalledAfterMinutes, const Operator& actor);
// `input` is a parsed controlInput: policy, pause, resume, intervene or reconcile.
void controlLoop(Call& call, const std::string& team, const std::string& client, const portus::Json& input);
// `action` is pause, reconcile or release. Release hands the sprint back to people and deletes the loop.
void manageLoop(Call& call, const std::string& team, const std::string& sprint, const portus::Json& expectedRevision,
                const std::string& action, const std::string& reason, const Operator& actor);

struct Claim {
    Breaker verdict;
    std::string id;  // set when allowed
};
// Permit one task: check it, ask Concordia outside any transaction, then check again and record. 409 when the task
// changed in between. A refused or unavailable check stays on the loop as a warning.
Claim claimTask(Call& call, const std::string& team, const std::string& client, const portus::Json& expectedRevision,
                const std::string& task, portus::FetchCancelFlag cancel);

std::vector<portus::Json> loopsToRun(Call& call);
// Move one loop as far as a single pass allows, asking Concordia outside any transaction when a start needs it.
void advanceLoop(Call& call, const portus::Json& candidate);
}
