#pragma once
#include "portus/json.hpp"

namespace actio {
portus::Json pmTrackedTask(const portus::Json& source);
bool pmTrackedTaskDiffers(const portus::Json& left, const portus::Json& right);
portus::Json mergePmTrackedTask(const portus::Json& base, const portus::Json& local,
                                const portus::Json& external, const portus::Json& patch);
std::string pmDescriptionHash(const portus::Json& description);
}
