// Domain: chat-integration
#pragma once
#include "portus/json.hpp"

namespace actio::chat {
// The application commands registered in a guild.
portus::Json backlogCommands();
// The answer to a command interaction: a public receipt, or a private explanation.
portus::Json backlogInteractionResponse(const portus::Json& input);
}
