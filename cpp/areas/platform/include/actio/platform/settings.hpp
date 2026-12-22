#pragma once
// The settings main.cpp reads before anything else. Same layers and order as Node's secretManager.init().
#include "actio/area.hpp"

namespace actio::platform {
// Opens every layer once: the environment, Excubitor's runtime config and addresses, the encrypted local
// config, then secrets from the Excubitor secret-agent. The result answers any key and reads as empty when
// unset. Throws when a layer is damaged or a named secret source does not answer, which must stop the startup.
//
// Give the result to Services::setting before assembleApp. The platform area recognises it there and does not
// open the layers a second time. `environment` and `fetch` default to the process and to portus::fetch.
Setting loadSettings(Setting environment = {}, Fetch fetch = {});
}
