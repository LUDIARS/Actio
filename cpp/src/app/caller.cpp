// Domain: identity-access
#include "actio/caller.hpp"
#include <algorithm>
#include "actio/local_owner.hpp"
#include "task_read.hpp"

namespace actio {
Caller callerOf(Call& call) {
    return {access::resolveTaskViewer(call), call.principal.localOwner(), call.principal.role == "admin"};
}

Caller localOwnerCaller() { return {{true, std::string(local_owner_id), {}}, true, false}; }

bool actsInTeam(portus::DbConnection& connection, portus::DbDeadline deadline, const Caller& caller, std::string_view team) {
    if (caller.admin) return true;
    if (team.empty() || team.contains('\0')) return false;
    return caller.localOwner ? taskTeamExists(connection, deadline, team) : std::ranges::find(caller.teamIds, team) != caller.teamIds.end();
}
}
