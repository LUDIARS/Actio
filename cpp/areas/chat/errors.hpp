// Domain: chat-integration
#pragma once
#include <stdexcept>
#include <string>

namespace actio::chat {
// A failure whose message and status may be shown to the user (Node's ChatError).
class ChatError : public std::runtime_error {
public:
    explicit ChatError(const std::string& message, int status = 409) : std::runtime_error(message), status(status) {}
    const int status;
};

// A rejected body or query. The chat routes answer 400 with one fixed sentence.
class InvalidInput : public std::runtime_error {
public:
    InvalidInput() : std::runtime_error("invalid chat input") {}
};
}
