// Domain: administration
#include "envelope.hpp"
#include "routes.hpp"
#include "schema_sync.hpp"
#include "settings_source.hpp"

namespace actio {
void register_platform(Area& area) {
    // Already installed when main() runs; tests and tools come through here first.
    const auto settings = platform::installSettings(area.services());
    platform::addEnvelope(area);
    platform::addInfoRoutes(area);
    platform::addAppSettings(area);
    platform::addActivityRoute(area);
    platform::addSecretRoutes(area, settings);
    platform::addUserPreferences(area);
    platform::addDatabaseViewer(area);
    platform::addModuleHost(area);
    area.atStart("cernere-schema", [](Call& call) { platform::syncProjectSchema(call.services); });
    // Node guards these whole prefixes, so an unknown address below them is refused before it is a 404.
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE"}) {
        for (const char* prefix : {"/api/settings/{rest:*}", "/api/admin/db/{rest:*}"})
            area.route(method, prefix, Guard::hasRole("admin"), [](HttpCall&) { return platform::notFoundReply(); });
    }
}
}
