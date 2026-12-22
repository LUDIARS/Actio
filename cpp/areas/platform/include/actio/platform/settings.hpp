#pragma once
#include "actio/area.hpp"

namespace actio::platform {
// Makes Services::setting read every layer: the environment, the encrypted local config and the secret-agent. main()
// calls it before it reads any setting; a later call returns the same source.
std::shared_ptr<SettingsSource> installSettings(Services& services);
}
