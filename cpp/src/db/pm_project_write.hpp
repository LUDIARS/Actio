// Domain: project-management
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// configKey is ACTIO_CONFIG_KEY and seals the connection token. Read it through Services::setting, because Excubitor
// may hand it over inside its runtime config and not as an environment variable.
portus::Json createPmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             const portus::Json& input, std::string_view owner,
                             std::string_view configKey);
portus::Json updatePmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             std::string_view id, const portus::Json& input, std::string_view configKey);
}
