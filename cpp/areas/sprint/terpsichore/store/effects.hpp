// Domain: sprint-human-gates
#pragma once
#include "persist.hpp"

namespace actio::sprint {
// Who starts the next sprint. It decides the wording of that sprint's history and whether people get a conversation.
enum class EffectMode { Manual, Autonomous, ScrumMaster };

// `effect` is the phase decision's: "none", "start_sprint" or "start_next_sprint". Refuses with 409 while the team
// has another active sprint or the next one is not an unheld plan.
void assertEffect(Gate& gate, const std::string& team, const std::string& id, std::string_view effect,
                  const std::optional<std::string>& next);
void applyEffect(Gate& gate, const std::string& team, const std::string& id, const std::string& actor,
                 std::string_view effect, const std::optional<std::string>& next, const Moment& now, EffectMode mode);
}
