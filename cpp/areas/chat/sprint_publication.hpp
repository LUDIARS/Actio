// Domain: chat-integration
#pragma once
#include "records.hpp"

namespace actio::chat {
// The text of one sprint post. `view` is Node's GateView.
std::string sprintSummary(const portus::Json& view, std::string_view webUrl, std::string_view heading);
// Records what has to be posted for a sprint, independently of delivery. Closing waits for the saved log and
// the delivered final summary.
void publishSprint(Records& records, const portus::Json& connection, const portus::Json& view, std::int64_t now,
                   std::string_view webUrl);
}
