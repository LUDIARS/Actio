// Domain: sprint-human-gates
#pragma once
#include <functional>
#include <optional>
#include <string>
#include "actio/area.hpp"

namespace actio::sprint {
// The Actio user linked to a Discord account in Cernere, or nothing when there is none. Throws when Cernere cannot say.
using DiscordIdentity = std::function<std::optional<std::string>(Call&, const std::string& discordId)>;

// One pass of the sprint conversations: observe every open sprint, publish what changed, then apply people's answers.
// Off without CONCORDIA_URL or while ACTIO_CHAT_MODE is "discord", and never for a team with its own chat connection.
void runSprintGates(Call& call, const DiscordIdentity& identity);
}
