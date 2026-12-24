// Domain: sprint-human-gates
#pragma once
#include <string>
#include "portus/json.hpp"

namespace actio::sprint {
// The text of the sprint conversation: one line per task, then the retrospective and the next plan once they
// exist. At most 24,000 UTF-16 units, and says so when it was cut.
std::string dialogueSummary(const portus::Json& snapshot);
}
