// Domain: project-management
#include "actio/area.hpp"
#include "portus/util.hpp"
#include "routes.hpp"

namespace actio {
void register_pm(Area& area) {
    // One lock for REST, WebSocket and the periodic job.
    const auto operations = std::make_shared<pm::Operations>();
    pm::addRoutes(area, operations);
    pm::addCommands(area, operations);
    area.every("pm", std::chrono::minutes(1), [operations](Call& call) {
        pm::runCycle(*operations, call.services, portus::now_ms());
    }, true, std::chrono::minutes(10));
}
}
