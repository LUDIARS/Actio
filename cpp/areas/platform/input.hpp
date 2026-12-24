// Domain: administration
#pragma once
// JavaScript's reading of loosely typed input, shared by this area's routes.
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "actio/area.hpp"

namespace actio::platform {
// parseInt(text, 10): leading digits after optional spaces and sign. Nothing for NaN.
std::optional<double> parseLeadingInteger(std::string_view text);
// c.req.query(name): the first value, percent-decoded.
std::string queryValue(const HttpCall& call, std::string_view name);
// Object.entries() of an object or an array.
std::vector<std::pair<std::string, portus::Json>> entriesOf(const portus::Json& value);
// `typeof value === "object"` and truthy.
inline bool isObjectLike(const portus::Json& value) { return value.is_object() || value.is_array(); }
bool truthy(const portus::Json& value);
// `await c.req.json()` for a route that reads one property next: any JSON value, or 400 invalid_json.
portus::Json jsonBody(const HttpCall& call);
}
