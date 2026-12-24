// Domain: sprint-human-gates
#pragma once
#include "../../store/gate.hpp"

namespace actio::sprint {
struct LoadedGate {
    portus::Json row;       // teamId, sprintId, revision, retrospective, nextSprintId
    portus::Json state;
    portus::Json snapshot;  // sprint, tasks, complete, retrospective, nextPlan
};

// 404 when the team has no such sprint.
portus::Json loadSprint(Gate& gate, const std::string& team, const std::string& id);
// Every attached task, whatever its project, lane or status, locked until the transaction ends.
portus::Json loadTasks(Gate& gate, const std::string& team, const std::string& id);
// Creates the gate row of a sprint seen for the first time. A closed sprint without one is a 409.
LoadedGate loadGate(Gate& gate, const std::string& team, const std::string& id);
}
