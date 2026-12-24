// Domain: service-runtime
#pragma once
#include "portus/json.hpp"

namespace actio {
// Parse a bounded UTF-8 JSON object before obtaining a database lease.
portus::Json parseWriteBody(std::string_view body);
// The same, but null for a malformed body, for routes that answer 403 or 404 before they complain about it.
portus::Json parseWriteBodyOrNull(std::string_view body);
}
