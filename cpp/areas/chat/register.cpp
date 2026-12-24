// Domain: external-modules
// Chat integration: backlog intake, sprint channels and discussions over Discord and Slack.
#include "actio/area.hpp"
#include "portus/id.hpp"
#include "routes.hpp"
#include "runtime.hpp"

namespace actio {
void register_chat(Area& area) {
    chat::addTeamRoutes(area);
    chat::addCommandRoutes(area);
    // Every database step and request has its own deadline, so a tick is not bounded as a whole.
    area.every("chat", std::chrono::seconds(30),
        [owner = portus::uuidv4()](Call& call) { chat::runChatTick(call.services, owner, chat::runtimeHooks(call.services)); },
        true, std::chrono::minutes(30));
}
}
