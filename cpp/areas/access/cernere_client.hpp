#pragma once
#include <memory>
#include "actio/access/cernere.hpp"

namespace actio::access {
// One WebSocket to Cernere's /ws/project, opened on first use and again after it was lost. Commands from any
// worker thread share it (src/auth/cernere-client.ts).
std::shared_ptr<CernereGateway> makeCernereClient(std::weak_ptr<Services> services);
// Signs this project in at Cernere and returns its token. Blocks; throws CernereError.
std::string projectToken(Services& services, const std::string& base);
}
