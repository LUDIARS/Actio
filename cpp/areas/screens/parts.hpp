// Domain: web-frontend
#pragma once
// Pieces several screens draw the same way.
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include "html.hpp"

namespace actio::screens {
// A stored value and the word people read.
using Choice = std::pair<std::string_view, std::string_view>;
// Empty when the value is unknown.
std::string_view labelOf(std::span<const Choice> choices, std::string_view value);
Html options(std::span<const Choice> choices, std::string_view chosen);
// <label> with its name above the control. Stands inside class="fields".
Html labelled(std::string_view name, const Html& control);
// The line that reports a change. It is always present, so that it can be swapped; a success leaves after four seconds.
Html message(std::string_view id, std::string_view text, bool failed);
}
