// Domain: project-management
#pragma once
#include "portus/json.hpp"

namespace actio {
portus::Json sealPmSourceConfig(std::string_view source, const portus::Json& input,
                               const portus::Json& previous, std::string_view key);
}
