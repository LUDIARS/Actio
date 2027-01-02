#pragma once
#include "html.hpp"
#include "portus/json.hpp"

namespace actio::screens {
// The pull requests a plugin attached to a task. The payload comes from outside, so entries of another shape are left out.
Html pullRequests(const portus::Json& payload);
// The same as [{id, label, url, state, review, reflection, seenAt}], for a declared screen.
portus::Json pullRequestFacts(const portus::Json& payload);
}
