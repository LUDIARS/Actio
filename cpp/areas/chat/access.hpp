// Domain: chat-integration
#pragma once
#include "actio/area.hpp"

namespace actio::chat {
// A person: the local owner or a Cernere login. The chat routes never accept API clients.
inline bool chatHuman(const Principal& user) {
    return user.localOwner() || (user.access == Access::Token && !user.id.empty() && user.id != "actio-local");
}

// Bot credentials and destinations belong to the owner of this PC or a system administrator.
inline bool chatAdministrator(const Call& call) {
    return chatHuman(call.principal) && (call.principal.localOwner() || call.teamRole == "admin");
}
}
