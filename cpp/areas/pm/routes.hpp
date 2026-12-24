// Domain: project-management
#pragma once
#include <memory>
#include "operations.hpp"

namespace actio::pm {
void addRoutes(Area& area, const std::shared_ptr<Operations>& operations);
void addCommands(Area& area, const std::shared_ptr<Operations>& operations);
}
