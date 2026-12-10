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
GroupCommandResult runLocalGroupCommand(portus::DbConnection& connection, portus::DbDeadline deadline,
                                       std::string_view action, const portus::Json& payload);
}
