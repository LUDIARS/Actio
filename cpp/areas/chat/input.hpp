// Domain: external-modules
#pragma once
// The request bodies of the chat routes and the replies of the review services, checked as Node's zod schemas do.
// Each function returns the normalized value in the schema's key order, or throws InvalidInput.
#include <initializer_list>
#include <string>
#include <string_view>
#include "portus/json.hpp"

namespace actio::chat {
portus::Json parseBody(std::string_view body);
// Throws unless value is an object holding only the given keys.
void onlyKeys(const portus::Json& value, std::initializer_list<std::string_view> keys);
// A trimmed string of min to max UTF-16 units.
std::string requiredText(const portus::Json& value, std::size_t min, std::size_t max);
// An integer from min to Number.MAX_SAFE_INTEGER.
double requiredInteger(const portus::Json& value, double min);
bool requiredFlag(const portus::Json& value);

// {revision, connection} for PUT connection and PUT destination.
struct ConnectionChange { double revision; portus::Json connection; };
ConnectionChange parseConnectionChange(std::string_view body, double minimumRevision);
portus::Json parseConfirmation(std::string_view body);
// The strict result of an intake review.
portus::Json parseReview(const portus::Json& value);
}
