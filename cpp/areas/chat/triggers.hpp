// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace actio::chat {
// The text after a leading backlog command. Empty optional for ordinary discussion, quoted commands included.
std::optional<std::string> backlogCommand(std::string_view content);
// Whether a message addresses a bot, so that it stays out of discussions.
bool isBotCommand(std::string_view content);
// The rest after `word` when it ends the command: at the end, before a space or before a colon.
std::optional<std::string> commandRest(std::string_view text, std::string_view word);
}
