// Domain: web-frontend
#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace actio::web {

struct Config {
    std::string host;
    int port = 0;
    std::filesystem::path dist;
    std::string backendHost;
    int backendPort = 0;
    // Host header sent to the backend. Empty in local mode: the backend must see the public origin Access signed for.
    std::string backendHostHeader;
    std::vector<std::string> allowedHosts;
};

using ReadSetting = std::function<std::string(const char* name)>;

// Same keys and defaults as the Node actio-web. Excubitor injects ACTIO_WEB_PORT, ACTIO_PORT and ACTIO_URL from the
// catalog; FRONTEND_PORT and BACKEND_PORT serve starts outside it. Throws std::invalid_argument on a bad value.
Config loadConfig(const ReadSetting& read, const std::filesystem::path& defaultDist);

}
