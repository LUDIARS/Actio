// Domain: sprint-human-gates
#pragma once
// The phase rules of Terpsichore with their refusals turned into answers, so the stores never see its exceptions.
#include "../../store/gate.hpp"
#include "terpsichore/sprint_phase.hpp"

namespace actio::sprint {
namespace phase = terpsichore::phase;

// A refusal by the rules is a PlanError 409, as Node maps SprintPhaseError.
inline phase::Decision decidePhase(const portus::Json& state, const portus::Json& snapshot, const portus::Json& command) {
    try {
        return phase::decide(state, snapshot, command);
    } catch (const phase::PhaseError& refused) {
        throw PlanError(refused.what());
    }
}
inline phase::Decision observePhase(const portus::Json& state, const portus::Json& snapshot) {
    return decidePhase(state, snapshot, portus::Json::object({{"action", "observe"}}));
}

// Stored rows that do not fit the rules answer 400 and are no PlanError, so nothing records them as a decision.
template<class Read>
auto readPhaseDocument(Read read) {
    try {
        return read();
    } catch (const phase::ShapeError& invalid) {
        throw WriteError(invalid.what());
    } catch (const portus::JsonError&) {
        throw WriteError("invalid_json");
    }
}
}
