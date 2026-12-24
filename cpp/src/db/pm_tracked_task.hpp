// Domain: project-management
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "portus/json.hpp"

namespace actio {
portus::Json pmTrackedTask(const portus::Json& source);
bool pmTrackedTaskDiffers(const portus::Json& left, const portus::Json& right);
portus::Json mergePmTrackedTask(const portus::Json& base, const portus::Json& local,
                                const portus::Json& external, const portus::Json& patch);
std::string pmDescriptionHash(const portus::Json& description);
// The tracked fields whose value differs from base, in the order Node lists them. Array order is ignored.
std::vector<std::string> pmChangedFields(const portus::Json& base, const portus::Json& version);
// Whether Node's trackedTaskSchema accepts the value for one tracked field.
bool pmTrackedFieldAccepts(std::string_view field, const portus::Json& value);
}
