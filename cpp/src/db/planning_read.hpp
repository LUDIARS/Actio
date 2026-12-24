// Domain: sprint-human-gates
#pragma once
#include "portus/db.hpp"

namespace actio {
std::string readPlanning(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view team);
}
