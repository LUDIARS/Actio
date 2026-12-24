// Domain: task-modules
#pragma once
#include "portus/json.hpp"

namespace actio {
// A task's deadline as submitted: epoch seconds or a date text, kept to the second. Returns the UTC text to store, or
// null for null. Throws WriteError "Invalid deadline".
portus::Json taskDeadline(const portus::Json& value);
// Normalize writable fields while retaining the distinction between omission and null.
portus::Json taskChanges(const portus::Json& input, const portus::Json& current);
}
