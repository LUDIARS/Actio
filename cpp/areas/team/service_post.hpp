#pragma once
#include <string>
#include "actio/area.hpp"

namespace actio::team {
// POST one JSON document to Concordia or Memoria within 10 seconds. Throws std::runtime_error with a message
// that names only the service: an address or a network error may carry credentials.
void postToService(const Services& services, const std::string& url, const portus::Json& body, const std::string& service);
}
