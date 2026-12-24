// Domain: web-frontend
#pragma once
#include <filesystem>
#include <optional>
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::web { struct StaticResolution; }

namespace actio::contracts {
// A served file lies inside the dist folder.
inline const auto static_path_contract = augur::post_only(
    [](const auto& resolution, const std::filesystem::path& dist, std::string_view) {
        if (!resolution) return true;
        const auto relative = resolution->file.lexically_normal().lexically_relative(dist.lexically_normal());
        return !relative.empty() && relative != "." && *relative.begin() != "..";
    });
}
