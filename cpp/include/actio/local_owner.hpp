// Domain: identity-access
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
inline constexpr std::string_view local_owner_id = "actio-local";

// The profile for an admitted direct loopback owner.
portus::Json localOwnerProfile();
// The row other tables reference. Names, addresses and roles stay in Cernere.
void provisionUser(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id);
// Insert the fixed user anchor if either backend has yet to create it.
void provisionLocalOwner(portus::DbConnection& connection, portus::DbDeadline deadline);
}
