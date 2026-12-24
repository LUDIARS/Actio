// Domain: web-frontend
#pragma once
// The support plan of a team as a form, and back. The browser sends the whole form for every change of its shape, and
// the server puts it together again, so nothing here depends on JavaScript.
#include <string>
#include <string_view>
#include "html.hpp"
#include "portus/json.hpp"

namespace actio::screens {
struct GuidanceForm {
    // The API's input with the texts as typed: blank lines stay until the plan is read again.
    portus::Json input;
    // The task whose definition is open.
    std::string task;
};

// `tasks` are the plan's tasks: only these can be chosen.
GuidanceForm readGuidanceForm(std::string_view body, const portus::Json& tasks);
// One change of shape, named by the button that was pressed. False when the name is something else.
bool reshape(GuidanceForm& form, std::string_view action);
// What the API is given: without the blank lines and spaces around them.
portus::Json tidyGuidance(const portus::Json& input);
// Names one state of a plan, to tell whether it changed since it was assessed or saved.
std::string guidanceMark(const portus::Json& input);
// Everything between <form> and its buttons.
Html guidanceFields(const GuidanceForm& form, const portus::Json& tasks, bool canEdit, bool unfold);
}
