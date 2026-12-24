// Domain: sprint-human-gates
#pragma once
// Node's SprintGateStore: reading, preparing and deciding the phase of a sprint people run.
#include <functional>
#include "../../store/clock.hpp"
#include "../../store/gate.hpp"

namespace actio::sprint {
struct Outcome {
    std::string outcome;  // "applied" or "rejected"
    std::string reason;
    bool rejected() const { return outcome == "rejected"; }
};

// What a delegate (the scrum master) wants to change, decided but not yet written.
struct DelegatedChange {
    std::string action;
    std::string effect;
    bool held;  // before the change
    std::optional<std::string> eventId;
};
// Both run in the decision's own transaction. A throw saves neither the answer nor the state.
struct Delegation {
    std::function<void(Gate&)> authorize;
    // Called before the first business write; also leaves the audit row.
    std::function<void(Gate&, const std::string& sprint, const DelegatedChange&)> permit;
};

portus::Json viewPhase(Call& call, const std::string& team, const std::string& sprint);
// Save the retrospective and the chosen next sprint. `input` is a parsed gateContext. `leaderOnly` checks the actor's
// team_members row again inside the transaction. Returns the new view.
portus::Json changeContext(Call& call, const std::string& team, const std::string& sprint, const std::string& actor,
                           const portus::Json& input, bool leaderOnly, const Delegation* delegation = nullptr);
// Apply one judgement exactly once per input.eventId. A refusal by the rules is stored and returned as "rejected"; the
// same ID with other content is a 409. The member order of `input` is part of the stored request hash.
Outcome decidePhaseOnce(Call& call, const std::string& team, const std::string& sprint, const std::string& actor,
                        const portus::Json& input, bool leaderOnly, const Delegation* delegation = nullptr);
std::optional<Outcome> eventOutcome(Call& call, const std::string& eventId);
// Store a refusal for an event no Actio user could be found for, unless it already has an outcome.
Outcome rejectExternal(Call& call, const std::string& team, const std::string& sprint, const std::string& eventId,
                       const std::string& reason);

struct Candidate { std::string team, sprint; };
// Every sprint that is not closed and not under autonomous control.
std::vector<Candidate> observedSprints(Call& call);
// Outbox rows without their payload: teamId, sprintId, revision, threadUrl.
std::vector<portus::Json> outboxRows(Call& call);
// The payload of one row as stored text, or nothing when the row has moved on since. Read alone, because one database
// answer has a size limit and a payload grows with its sprint.
std::optional<std::string> outboxPayload(Call& call, const portus::Json& row);
void recordDelivery(Call& call, const portus::Json& row, const std::string& status,
                    const std::optional<std::string>& threadUrl, const std::optional<std::string>& lastError);
}
