// Domain: external-modules
#pragma once
#include "shape.hpp"

namespace actio::plansupport {
// schema.parse(await c.req.json().catch(() => null)): a rejected body is 400 with the joined messages.
portus::Json readInput(const shape::Type& type, portus::Json value);
}
