#pragma once
#include "actio/area.hpp"
#include "html.hpp"

namespace actio::screens {
// The part of a page around its content: header, menu and the signed-in person.
Html menuAround(const HttpCall& call, const std::string& current);
// One card for every menu entry of a category ("event", "task" or "other") that the reader may open.
Html menuCards(const Principal& reader, std::string_view category);
// <html> attribute from the reader's choice: "light", "dark" or empty for the device setting.
std::string chosenTheme(const HttpCall& call);
}
