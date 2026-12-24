// Domain: web-frontend
#pragma once
#include "html.hpp"
#include "portus/json.hpp"

namespace actio::screens {
// The pull requests a plugin attached to a task. The payload comes from outside, so entries of another shape are left out.
Html pullRequests(const portus::Json& payload);
}
