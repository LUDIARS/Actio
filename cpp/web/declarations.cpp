#include "declarations.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <vector>
#include "portus/json.hpp"

namespace actio::web {
Declarations readDeclarations(const std::filesystem::path& folder) {
    std::error_code failed;
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator at(folder, failed), end; !failed && at != end; at.increment(failed))
        if (at->path().extension() == ".json") files.push_back(at->path());
    std::ranges::sort(files);
    auto all = portus::Json::array();
    for (const auto& path : files) {
        std::ifstream file(path, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(file), {}};
        try {
            all.push_back(portus::Json::parse(text));
        } catch (const portus::JsonError& error) {
            const auto name = path.filename().u8string();
            return {500, portus::Json::object({{"error", "broken_declaration"}, {"file", std::string(name.begin(), name.end())}, {"message", error.what()}}).dump()};
        }
    }
    return {files.empty() ? 404 : 200, all.dump()};
}
}
