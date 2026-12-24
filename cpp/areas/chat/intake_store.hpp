// Domain: chat-integration
#pragma once
#include "records.hpp"

namespace actio::chat {
// Backlog intakes: created from an explicit request, rebuilt when their source changes, confirmed by a person.
class IntakeStore {
public:
    explicit IntakeStore(Records& records) : records_(records) {}
    struct Received { std::string backlogChannel, enabledAt; bool allowNew = true; };
    // Store a message and update the intake it belongs to.
    void receive(const portus::Json& message, const Received& options, std::int64_t now);
    // Store a review of one revision. A null review records why none was possible.
    void review(std::string_view team, std::string_view id, double revision, const portus::Json& value,
                const portus::Json& error, std::int64_t now);
    // Create the backlog task and return its ID. A repeated confirmation returns the same task.
    std::string confirm(std::string_view team, std::string_view id, std::string_view actor, const portus::Json& input,
                        std::int64_t now, bool requireLeader);

private:
    Records& records_;
};
// Missing essentials always come back as questions, whatever the reviewer answered.
portus::Json requireIntakeInformation(const portus::Json& review);
}
