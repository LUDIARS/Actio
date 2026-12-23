#pragma once
#include <functional>
#include <string>
#include "portus/http.hpp"

namespace actio {
// Determine ownership from the direct socket and request headers.
bool allowsLocalOwner(const portus::RequestContext& request);

// Where the boundary in cpp/areas/access leaves what it confirmed. Only it writes this key of request.state.
inline constexpr const char* localAccessKey = "localAccess";
inline constexpr const char* throughAccess = "cf-access";
// The owner, directly or through Cloudflare Access after the boundary verified the assertion.
bool isLocalOwnerRequest(const portus::RequestContext& request);

// Read and validate the settings for the loopback candidate.
bool readLocalMode(const std::function<std::string(const std::string&)>& setting);
}
