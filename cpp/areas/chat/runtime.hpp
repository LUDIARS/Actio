// Domain: chat-integration
#pragma once
#include "cycle.hpp"
#include "providers.hpp"

namespace actio::chat {
// Where a tick gets its providers, time and phases. Tests replace them.
struct RuntimeHooks {
    std::function<Providers(const Services&, const portus::Json& connection)> providers;
    Now now;
    SprintPhases phases;
};
RuntimeHooks runtimeHooks(Services& services);
// One tick over every enabled connection. Only the holder of the database lease does any work, so Node and this
// process may both run. A failing connection never stops the others.
void runChatTick(Services& services, std::string_view owner, const RuntimeHooks& hooks);
}
