// Domain: autonomous-sprint
#pragma once
#include "actio/area.hpp"

namespace actio::sprint {
// One pass over every running loop. A loop that fails is logged and does not stop the others.
void runAutonomousSprints(Call& call);
}
