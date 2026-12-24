// Domain: team-management
#pragma once
#include <optional>
#include <string>
#include "actio/area.hpp"

namespace actio::team {
// GET from Concordia within 10 seconds. Nothing when it cannot be reached; the reason never leaves this call,
// because an address or a network error may carry credentials.
std::optional<portus::FetchResponse> concordiaGet(const Services& services, const std::string& url);
// The response body, or null when it is not JSON.
portus::Json responseJson(const portus::FetchResponse& response);
}
