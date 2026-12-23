#pragma once
// A page outside the menu, for a reader who may not be signed in. It says nothing about who reads it.
#include "actio/area.hpp"
#include "html.hpp"

namespace actio::screens {
struct PlainPage {
    std::string title;
    // A file in cpp/web/public next to ui.css.
    std::string stylesheet;
    Html body;
    int status = 200;
};
portus::Reply showPlain(const HttpCall& call, const PlainPage& page);

void addPublicIssueScreen(Area& area);
}
