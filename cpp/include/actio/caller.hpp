// Domain: identity-access
#pragma once
// The person a task operation acts for, passed explicitly so that no write falls back to a fixed owner.
#include <string>
#include "actio/access/task_view.hpp"

namespace actio {
struct Caller : access::TaskViewer {
    // The person at this PC. They act as leader of every synced team without a membership row.
    bool localOwner = false;
    // An Actio administrator, from the verified token.
    bool admin = false;

    bool owns(const portus::Json& task) const {
        return task.at("ownerId") == portus::Json(userId) || task.at("assigneeId") == portus::Json(userId);
    }
};

// Reads the memberships of a token user, so reject anonymous callers first.
Caller callerOf(Call& call);
Caller localOwnerCaller();

// Node's canAccessTeam: an administrator, a member, or the local owner of a synced team.
bool actsInTeam(portus::DbConnection& connection, portus::DbDeadline deadline, const Caller& caller, std::string_view team);
}
