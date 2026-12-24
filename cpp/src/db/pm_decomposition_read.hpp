// Domain: project-management
#pragma once
#include "pm_critical_path.hpp"

namespace actio {
portus::Json calculatePmDecomposition(const std::vector<portus::DbRow>& rows,
                                       std::chrono::system_clock::time_point now);
portus::Json readPmDecomposition(portus::DbConnection& connection, portus::DbDeadline deadline,
                                  std::string_view project);
}
