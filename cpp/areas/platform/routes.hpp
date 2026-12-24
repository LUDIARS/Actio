// Domain: administration
#pragma once
#include <memory>
#include "actio/area.hpp"

namespace actio::platform {
class SettingsSource;
void addInfoRoutes(Area& area);
void addAppSettings(Area& area);
void addSecretRoutes(Area& area, std::shared_ptr<SettingsSource> source);
void addUserPreferences(Area& area);
void addDatabaseViewer(Area& area);
void addModuleHost(Area& area);
// GET /api/admin/activity-logs.
void addActivityRoute(Area& area);
}
