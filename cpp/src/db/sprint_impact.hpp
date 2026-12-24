// Domain: sprint-human-gates
#pragma once
#include "portus/json.hpp"

namespace actio {
portus::Json planningSprintImpact(const portus::Json& sprint, const portus::Json& tasks);
}
