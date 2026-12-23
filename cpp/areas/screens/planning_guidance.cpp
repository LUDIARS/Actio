// The place of the planning guidance: how the plan stands, its editor and its runs. Empty until that screen is moved.
// A part may read plan.data() and plan.projects(), which are loaded before it is asked for.
#include "planning.hpp"

namespace actio::screens {
Html guidancePart(Planning&) { return html(R"(<div id="planning-guidance"></div>)"); }
}
