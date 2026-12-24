// Domain: sprint-human-gates
#pragma once
// Who holds a team's scrum master role, and the audit of every change (sprint_scrum_masters, ..._events).
#include <optional>
#include <string>
#include <string_view>
#include "../terpsichore/store/phases.hpp"

namespace actio::sprint {
inline constexpr std::string_view scrumMasterHolder = "terpsichore";
inline constexpr std::string_view scrumMasterScope = "scrum-master";
// The decider kept in the phase history; the session or client that acted is in sprint_scrum_master_events.
inline constexpr const char* scrumMasterActor = "scrum-master:terpsichore";

// Who is acting in the role: `ai-session:<id>` without a client, `api-client:<row ID>` with one.
struct Delegate {
    std::string actor;
    std::optional<std::string> client;
};

// `ai-session:<id>` for a well-formed session ID, otherwise nothing.
std::optional<std::string> aiSessionActor(const std::optional<std::string>& session);
// holder, clientId (null: an AI session on this PC), assignedBy, assignedAt.
std::optional<portus::Json> findScrumMaster(Gate& gate, std::string_view team, std::string_view lock = {});
void recordScrumMaster(Gate& gate, std::string_view team, const std::optional<std::string>& sprint,
                       std::string_view action, std::string_view actor, const std::optional<std::string>& gateEvent,
                       const std::string& now);

std::optional<portus::Json> readScrumMaster(Call& call, const std::string& team);
// 409 while the team runs autonomously: one AI decides for a team.
void assignScrumMaster(Call& call, const std::string& team, const std::optional<std::string>& client,
                       const std::string& actor);
void removeScrumMaster(Call& call, const std::string& team, const std::string& actor);

// 403 unless the team's role is assigned to exactly this delegate and its credentials still hold.
void verifyScrumMaster(Call& call, const std::string& team, const Delegate& delegate);
// The conditions of a delegated phase change. `startPermitted` only after Concordia allowed this request to start.
Delegation scrumMasterDelegation(const std::string& team, const Delegate& delegate, bool startPermitted);
// Keep the fact that a start was put off because the breaker was open or did not answer.
void recordBlockedStart(Call& call, const std::string& team, const std::string& sprint, std::string_view verdict,
                        const std::string& actor);
}
