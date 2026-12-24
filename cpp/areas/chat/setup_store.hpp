// Domain: chat-integration
#pragma once
#include <vector>
#include "records.hpp"

namespace actio::chat {
// Local teams and projects, and the connection of a team to its Discord or Slack channel.
class SetupStore {
public:
    explicit SetupStore(Records& records) : records_(records) {}
    std::string createTeam(std::string_view name, std::string_view actor, std::int64_t now);
    std::string createProject(std::string_view code, std::string_view name, const std::vector<std::string>& teams,
                              std::string_view actor, std::int64_t now);
    // `value` is a normalized connection with its teamId. A destination actor allows moving to another channel.
    portus::Json saveConnection(const portus::Json& value, double revision, std::int64_t now,
                                std::string_view destinationActor = {});
    // Moves a stopped connection while holding the runtime lease, so no delivery is in flight.
    portus::Json changeDestination(const portus::Json& value, double revision, std::string_view actor, std::int64_t now);

private:
    Records& records_;
};
}
