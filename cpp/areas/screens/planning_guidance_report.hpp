// Domain: web-frontend
#pragma once
#include "html.hpp"
#include "portus/json.hpp"

namespace actio::screens {
// What the assessment says, except for the judgments that are fetched on request.
Html guidanceReport(const portus::Json& report);
Html guidanceCards(const portus::Json& cards);
}
