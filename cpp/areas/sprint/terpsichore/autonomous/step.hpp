// Domain: autonomous-sprint
#pragma once
// One move of an autonomous loop through the phases.
#include <optional>
#include "../../autonomous/breaker.hpp"
#include "../../autonomous/loop.hpp"

namespace actio::sprint {
// A start that needs Concordia's permission first, bound to the snapshot it was prepared for.
struct PermitRequest {
    std::string effect;
    std::string fingerprint;
};
struct Permit {
    PermitRequest request;
    Breaker verdict;
};

// `effect` is "observe", "start_sprint", "start_next_sprint" or "claim_task". A paused loop never moves, and only
// an observation goes ahead without a permission.
bool canAdvanceLoop(std::string_view status, std::string_view effect, std::optional<Breaker> breaker);
// The warning a refused check leaves on the loop.
std::string breakerWarning(Breaker verdict);
// Set the warning once; an unchanged one writes nothing.
void warnLoop(Gate& gate, const portus::Json& run, const std::string& warning, const Moment& now);
// Returns what to ask Concordia for, or nothing when this step is done.
std::optional<PermitRequest> stepPhase(Gate& gate, const portus::Json& run, const Moment& now,
                                       const std::optional<Permit>& permit);
}
