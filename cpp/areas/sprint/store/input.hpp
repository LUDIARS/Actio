// Domain: sprint-human-gates
#pragma once
// The zod checks the sprint routes share. A refusal is 400; its wording is not zod's (decided difference Z1).
#include <initializer_list>
#include <string>
#include <string_view>
#include "portus/json.hpp"

namespace actio::sprint {
// z.object(...).strict(): an object whose keys are all known. `input` is null when the body was not JSON.
void requireObject(const portus::Json& input, std::initializer_list<std::string_view> keys);
// z.string().trim().min(1).max(limit), counted in UTF-16 units and trimmed as JavaScript does.
std::string trimmedText(const portus::Json& input, std::string_view key, std::size_t limit);
// z.string().trim().min(1).max(200) on a bare value.
std::string identity(const portus::Json& value, std::string_view key);
// z.number().int().min(min).max(max)
double wholeNumber(const portus::Json& input, std::string_view key, double min, double max);
// z.string().max(limit), untrimmed.
std::string plainText(const portus::Json& input, std::string_view key, std::size_t limit);
// z.string().regex(/^[a-f0-9]{64}$/)
std::string sourceFingerprint(const portus::Json& input);
}
