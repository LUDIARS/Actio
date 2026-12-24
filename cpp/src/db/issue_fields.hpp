// Domain: task-modules
#pragma once
#include "portus/json.hpp"

namespace actio {
std::string validateIssueField(const portus::Json& definition, std::string_view target,
                               const portus::Json& value);
}
