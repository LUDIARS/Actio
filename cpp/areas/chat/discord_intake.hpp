// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include "portus/json.hpp"

namespace actio::chat {
// The footer that marks this application's own command receipts.
inline constexpr std::string_view command_receipt = "actio-backlog-command:v1";
struct DiscordTarget { std::string channelId, messageId; };
// A message link of the given guild. Links are identifiers, never addresses to fetch.
std::optional<DiscordTarget> discordTarget(std::string_view text, std::string_view guild);
// A Discord message as stored, before teamId and actorId are added. The author's ID is dropped here.
portus::Json discordIncoming(const portus::Json& message, std::string_view guild, std::string_view channel,
                             const portus::Json& parent, std::string_view botId);
}
