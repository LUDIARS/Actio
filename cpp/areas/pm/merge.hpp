#pragma once
// Conflicts whose fields overlap are merged by the configured model (modules/pm/llm, domain/merge-prompt.ts).
#include "database.hpp"

namespace actio::pm {
bool mergeConfigured(const Services& services);
// Ask the model for the overlapping fields. Throws std::runtime_error with the reason.
std::string askModel(const Services& services, const std::string& request);
std::string mergeRequest(const portus::Json& base, const portus::Json& local, const portus::Json& external,
                         std::span<const std::string> fields);
struct ParsedMerge {
    portus::Json fields;
    std::string reason;
};
// Accept exactly the requested fields with valid values. Throws std::runtime_error otherwise.
ParsedMerge parseMerge(const std::string& content, std::span<const std::string> fields);
// The answer of POST /api/pm/conflicts/:id/auto-merge. Throws WriteError (404, 409, 503). A failed model call
// leaves the conflict to a human.
portus::Json autoMerge(Database& database, std::string_view conflict);
}
