// Domain: sprint-human-gates
#pragma once
// Concordia's sprint conversations: publish the current phase, read people's answers, confirm each one.
#include <optional>
#include <string>
#include <vector>
#include "actio/area.hpp"

namespace actio::sprint {
struct Delivery {
    std::string status;  // "pending", "delivered", "failed" or "unknown"
    std::optional<std::string> threadUrl;
    std::optional<std::string> lastError;
};

// Every call returns the database lease first. Failures are std::runtime_error with a message fit to store.
class DialogueClient {
public:
    // Throws when the address is unset or carries credentials, a query or a fragment.
    DialogueClient(Call& call, const std::string& base);
    Delivery publish(const portus::Json& projection);
    // Refuses the whole answer when one event is malformed, so nothing half-read is acted on.
    std::vector<portus::Json> events();
    void acknowledge(const std::string& eventId, const std::string& outcome, const std::string& reason);

private:
    portus::Json send(const char* method, const std::string& path, const std::optional<portus::Json>& body);
    Call& call_;
    std::string base_;
};
}
