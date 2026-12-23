#pragma once
#include "actio/area.hpp"
#include "html.hpp"

namespace actio::screens {
// The part of a page around its content: header, menu and the signed-in person.
Html menuAround(const HttpCall& call, const std::string& current);
// <html> attribute from the reader's choice: "light", "dark" or empty for the device setting.
std::string chosenTheme(const HttpCall& call);
// The buttons that change it.
Html themeSwitch(const HttpCall& call);
}
