// Domain: web-frontend
#pragma once
#include <string_view>
#include "actio/area.hpp"
#include "html.hpp"

namespace actio::screens {
// The "?" beside the title of a page and the window it opens. Empty when help_data.cpp has nothing for `path`.
// The page's stylesheet needs `@import "/help.css";`.
Html helpButton(const Principal& reader, std::string_view path);
}
