// Domain: administration
#pragma once
#include "actio/area.hpp"

namespace actio::platform {
// Makes Services::setting read every layer: the environment, the encrypted local config and the secret-agent. main()
// calls it before it reads any setting; a later call returns the same source.
std::shared_ptr<SettingsSource> installSettings(Services& services);
// Encrypts a JSON object of settings and replaces the local config with it. `environment` supplies ACTIO_CONFIG_KEY and
// the place, as for reading. Throws without changing the old file. A caller must not print what it throws.
void saveLocalConfig(std::string_view settings, const Setting& environment);
}
