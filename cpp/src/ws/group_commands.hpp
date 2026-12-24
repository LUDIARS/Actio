// Domain: realtime-channel
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
struct GroupCommandResult {
    portus::Json response;
    portus::Json notification;
    std::vector<std::string> recipients;
};

bool isGroupScheduleCommand(std::string_view action);
std::vector<std::string> groupPushRecipients(const std::vector<std::string>& members, std::string_view actor);
// Run one command as `user`, whose display name goes into the notification of the two that create a row.
GroupCommandResult runGroupCommand(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                                   std::string_view userName, std::string_view action, const portus::Json& payload);
}
