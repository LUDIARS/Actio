// Domain: administration
#pragma once
#include "actio/area.hpp"

namespace actio::platform {
// Runs once per start, whatever ACTIO_BACKGROUND_JOBS says, as in Node. A Cernere that refuses or does not answer is
// logged and changes nothing here. Blocks for up to 30 seconds.
void syncProjectSchema(Services& services);
}
