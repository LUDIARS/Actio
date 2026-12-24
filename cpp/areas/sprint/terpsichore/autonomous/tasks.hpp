// Domain: autonomous-sprint
#pragma once
#include "../../autonomous/loop.hpp"

namespace actio::sprint {
// total, done, cancelled, blocked and stalledTaskIds: active tasks untouched since the loop's limit.
portus::Json summarizeLoopTasks(const portus::Json& tasks, const portus::Json& run, const Moment& now);
// The task `id` when an AI may start it now: defined, assigned, open, and every dependency in the team done. Else 409.
portus::Json eligibleTask(Gate& gate, const portus::Json& tasks, const portus::Json& run, const std::string& id);
// 409 while a manual delegation may still be working on one of the tasks.
void requireNoManualExecution(Gate& gate, const std::string& team, const portus::Json& tasks);
}
