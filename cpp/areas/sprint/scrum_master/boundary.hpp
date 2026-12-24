// Domain: sprint-human-gates
#pragma once
#include <string_view>
#include "portus/http.hpp"

namespace actio::sprint {
inline constexpr std::string_view scrumMasterHeader = "x-actio-scrum-master";

// The two writes a declared scrum master may make: the phase context and the phase decision.
bool isPhaseWrite(std::string_view method, std::string_view path);
// Refuses every other write under /api that carries the scrum master header, whatever its value.
portus::Reply scrumMasterBoundary(portus::RequestContext& request, const portus::Next& next);
}
