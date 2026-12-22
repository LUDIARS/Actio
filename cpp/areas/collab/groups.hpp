#pragma once
// Group membership as modules/group/routes.ts and src/ws/commands/group.ts read and write it. Every function runs on
// the caller's connection, inside its transaction when it writes, and rejects with WriteError so that REST and
// WebSocket share the wording.
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::collab {
struct Session {
    portus::DbConnection& connection;
    portus::DbDeadline deadline;
};

// {groups} of the user with member counts, oldest membership first.
portus::Json listMyGroups(Session db, std::string_view user);
// {group} with members, schedules and events. 404 before 403.
portus::Json readGroupDetail(Session db, std::string_view group, std::string_view user);
// {users} with IDs only.
portus::Json listInvitableUsers(Session db);

// The user's role in the group, or nullopt for a non-member.
std::optional<std::string> memberRole(Session db, std::string_view group, std::string_view user);
// A system administrator, the group's owner or a leader. The local owner gets no exception.
bool canManageGroup(std::string_view systemRole, const std::optional<std::string>& memberRole);
// The group's name once it exists (404) and the user manages it (403 with the given message).
std::string requireManagedGroup(Session db, std::string_view group, std::string_view user, std::string_view systemRole,
                                const char* refusal);

// Create the group with the user as its owner and return its ID.
std::string createGroup(Session db, std::string_view user, const portus::Json& input);
// Add the user as a member (404, 409) and return the group's name.
std::string joinGroup(Session db, std::string_view group, std::string_view user);
// Remove the user (404 when not a member) and return the group's name, or its ID when it has none.
std::string leaveGroup(Session db, std::string_view group, std::string_view user);
// Add the target as a member, or 409 when it already belongs.
void inviteMember(Session db, std::string_view group, std::string_view target);
// Set leader or member. Rejects an unknown role (400), a missing member (404) and the owner (403), in that order.
std::string changeMemberRole(Session db, std::string_view group, std::string_view target, const portus::Json& role);

// Check {enabledModules} against ACTIO_MODULES and return the array.
const portus::Json& requireModules(const portus::Json& input);
// Everyone in the group except the actor.
std::vector<std::string> otherMembers(Session db, std::string_view group, std::string_view actor);
}
