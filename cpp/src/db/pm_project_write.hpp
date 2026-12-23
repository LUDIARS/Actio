#pragma once
#include "actio/local_owner.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// An empty key reads ACTIO_CONFIG_KEY from the environment.
portus::Json createPmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             const portus::Json& input, std::string_view owner = local_owner_id,
                             std::string_view configKey = {});
portus::Json updatePmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             std::string_view id, const portus::Json& input);
}
