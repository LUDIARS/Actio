#include "actio/area.hpp"
#include "actio/team/ledger.hpp"
#include "task_notifications.hpp"

namespace actio {
void register_team(Area& area) {
    // Weak, so the hook of a finished App does nothing.
    const std::weak_ptr<Services> owner = area.sharedServices();
    setTaskObserver([owner](const portus::Json& before, const portus::Json& after) {
        if (const auto services = owner.lock())
            team::recordLedgerEvent(*services, team::taskStatusLedgerEvent(before, after, "human"));
    });
}
}
