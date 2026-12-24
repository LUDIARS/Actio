// Domain: sprint-human-gates
#pragma once
#include <string>
#include <string_view>
#include "actio/area.hpp"
#include "gate.hpp"

namespace actio::sprint {
// The row ID of an active API client that holds `scope` and belongs to the person assigning it (an admin may
// name anyone's). Everything else is one 403 with `refusal`, so the answer never says which check failed.
std::string assignableClient(Call& call, const std::string& clientId, std::string_view scope, const char* refusal);
// Whether an API client row is active and still holds `scope`. The row stays locked until the transaction ends, so
// revoking it cannot overtake the write it authorizes.
bool clientActive(Gate& gate, const std::string& id, std::string_view scope);
}
