#pragma once
#include <string>
#include <string_view>
#include "actio/area.hpp"

namespace actio::sprint {
// The row ID of an active API client that holds `scope` and belongs to the person assigning it (an admin may
// name anyone's). Everything else is one 403 with `refusal`, so the answer never says which check failed.
std::string assignableClient(Call& call, const std::string& clientId, std::string_view scope, const char* refusal);
}
