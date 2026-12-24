// Domain: identity-access
#pragma once
// Admission checks that actio::Guard cannot express. Call them first in a handler, before reading the body.
#include <string>
#include <string_view>
#include "actio/area.hpp"

namespace actio::access {
struct ApiClient {
    std::string id;      // api_clients.id, Node's apiClientId; not the X-API-Client-ID header value
    std::string userId;  // the user the client acts for, always with the role "general"
};

// Admit an external client for one scope in the order of Node's requireApiKey, and record its last use.
// Rejects with 401 or 403 and Node's body. The caller's own principal does not matter.
ApiClient requireApiClient(HttpCall& call, std::string_view scope);

// The service path of Node's requireTeamRole, for a call already admitted by requireApiClient: the user named in
// X-Decided-By must be a human who leads (or, when `leader` is false, belongs to) the team.
// Sets call.teamRole and returns the decider's user ID. Rejects with 403.
std::string requireDecidedBy(HttpCall& call, std::string_view team, bool leader);

// Node's requireLoopbackOrAdmin. A Cloudflare Access owner is not enough. Answer 403 `Forbidden` on false.
bool loopbackOrAdmin(const Call& call);

// Node's allowLocalOwnerOr(requireRole("admin")). Answer 403 `Forbidden` on false.
bool localOwnerOrAdmin(const Call& call);

// A person who signed in through Cernere. False for the local owner, an AI member and an anonymous caller.
// A call admitted by requireApiClient is a service and must not ask this.
bool humanLogin(const Call& call);
}
