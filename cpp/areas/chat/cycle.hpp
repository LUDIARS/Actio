// Domain: chat-integration
#pragma once
#include <optional>
#include "delivery.hpp"
#include "remote.hpp"

namespace actio::chat {
// The sprint phases owned by the sprint area. An empty `view` means that area is not linked in yet: sprints are
// then neither published nor reported as absent, and everything else runs.
struct SprintPhases {
    std::function<std::vector<std::string>(const std::string& team)> candidates;
    std::function<portus::Json(const std::string& team, const std::string& sprint)> view;
};

struct Cycle {
    Records& records;
    const portus::Json& connection;
    Transport& transport;
    IntakeReviewer& reviewer;
    const SprintPhases& phases;
    std::string webUrl;
    Remote remote;
    Now now;
    OwnsLease ownsLease;
};
// One pass over one connection: publish sprints, import messages, review intakes, deliver the outbox.
void runChatConnection(const Cycle& cycle);
}
