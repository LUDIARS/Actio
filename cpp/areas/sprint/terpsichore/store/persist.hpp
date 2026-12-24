// Domain: sprint-human-gates
#pragma once
#include "../../store/clock.hpp"
#include "snapshot.hpp"

namespace actio::sprint {
// What the change means for the sprint conversation in Concordia: keep it up to date, only close one that already
// exists, or leave it alone.
enum class Dialogue { Update, Close, Silent };

struct Change {
    std::string action;
    std::optional<std::string> actor;  // null: Actio observed it by itself
    std::string reason;
    std::optional<std::string> eventId;  // null: a new ID
    Dialogue dialogue = Dialogue::Update;
};

// The key that ties a Concordia conversation to one sprint.
std::string dialogueKey(std::string_view team, std::string_view sprint);
// Save the state against the revision in `row`, with its exact history copy and the conversation to publish.
// 409 when another decision got there first.
void persist(Gate& gate, const portus::Json& row, portus::Json state, const portus::Json& snapshot,
             const Change& change, const Moment& now);
}
