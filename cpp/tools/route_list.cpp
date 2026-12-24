// Domain: service-runtime
#include <cstdio>
#include "actio/app.hpp"

int main() try {
    const auto app = actio::assembleApp("route-list", actio::makeServices(true, {}));
    for (const auto& route : app.options.routes) std::printf("%s %s\n", route.method.c_str(), route.path.c_str());
    for (const auto& command : app.commands) std::printf("WS %s.%s\n", command.module.c_str(), command.action.c_str());
    for (const auto& job : app.jobs) std::printf("JOB %s\n", job.name.c_str());
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
