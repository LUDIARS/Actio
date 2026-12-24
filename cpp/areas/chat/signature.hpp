// Domain: chat-integration
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace actio::chat {
// Discord's Ed25519 signature over timestamp + body, at most five minutes old. key and signature are hex.
bool validDiscordSignature(std::string_view body, std::string_view timestamp, std::string_view signature,
                           std::string_view key, std::int64_t now);
// Compares secrets of equal length in constant time.
bool sameSecret(std::string_view actual, std::string_view expected);
}
