#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace actio::web {
// Where a declared screen reads its app, scenes, parts and the operations from, all at once.
inline constexpr std::string_view declarations_path = "/ui/declarations.json";

struct Declarations {
    int status = 200;
    std::string body;
};
// The *.json of a folder, read each time, as one JSON array in the order of their names. A file that is not JSON makes
// the answer an error that names it, because whoever just edited it is the one looking at the page.
Declarations readDeclarations(const std::filesystem::path& folder);
}
