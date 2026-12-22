#pragma once
// The row that puts a team's sprint under autonomous control (autonomous_sprint_runs).
#include <optional>
#include <string_view>
#include "../store/gate.hpp"

namespace actio::sprint {
// Fields in Node's LoopRun order, so a stored copy reads the same from both backends.
std::optional<portus::Json> findLoop(Gate& gate, std::string_view team);
}
