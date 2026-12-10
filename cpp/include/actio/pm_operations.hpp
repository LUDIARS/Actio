#pragma once
#include <functional>
#include "portus/http.hpp"
#include "portus/net.hpp"

namespace actio {
using PmFetch = std::function<portus::FetchResponse(const std::string&, const portus::FetchRequest&)>;

// Register the candidate's direct routes. An empty transport leaves them unavailable.
void addPmOperationRoutes(portus::HttpServerOptions& options, bool localMode, PmFetch fetch);

// Empty configuration disables the bridge. A configured target is always IPv4 loopback.
PmFetch makePmNodeTransport(std::string_view nodePort, int listenPort);
}
