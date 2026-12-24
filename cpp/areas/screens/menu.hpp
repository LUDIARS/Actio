// Domain: web-frontend
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "actio/area.hpp"
#include "html.hpp"

namespace actio::screens {
// The part of a page around its content: header, menu and the signed-in person.
Html menuAround(const HttpCall& call, const std::string& current);
// One card for every menu entry of a category ("event", "task" or "other") that the reader may open.
Html menuCards(const Principal& reader, std::string_view category);
// <html> attribute from the reader's choice: "light", "dark" or empty for the device setting.
std::string chosenTheme(const HttpCall& call);
// The buttons that change it.
Html themeSwitch(const HttpCall& call);

namespace menu {
struct Item { std::string_view path, label; bool removable = false, adminOnly = false; };
struct Group { std::string_view id, label; std::vector<Item> items; };
struct Category { std::string_view id, label; std::vector<Group> groups; };
const std::vector<Category>& categories();
// The paths this browser hides, kept in a cookie. keep() puts a new choice into an answer.
std::vector<std::string> hidden(const HttpCall& call);
void keep(portus::Reply& reply, const std::vector<std::string>& hidden);
}
}
