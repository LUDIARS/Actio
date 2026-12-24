// Domain: identity-access
#pragma once
#include <functional>
#include <string>
#include "portus/http.hpp"

namespace actio {
// Determine ownership from the direct socket and request headers.
bool allowsLocalOwner(const portus::RequestContext& request);

// Read and validate the settings for the loopback candidate.
bool readLocalMode(const std::function<std::string(const std::string&)>& setting);
}
