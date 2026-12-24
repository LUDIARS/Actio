// Domain: web-frontend
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace actio::web {

// "host:port" or "[::1]:port" to the lower-case host name.
std::string hostnameOf(std::string_view host);

// Refuses requests that DNS rebinding could route here: only loopback names, IP literals and configured hosts pass.
bool isAllowedHost(std::string_view host, const std::vector<std::string>& allowed);

// The three backend paths the frontend calls on its own origin.
bool isProxiedPath(std::string_view path);

struct StaticResolution {
    std::filesystem::path file;
    bool fallback = false; // index.html answered for a client-side route
    bool operator==(const StaticResolution&) const = default;
};

// The file itself, then <path>.html, then <path>/index.html, then index.html when the path has no extension.
std::optional<StaticResolution> resolveStaticPath(const std::filesystem::path& dist, std::string_view path);

std::string_view contentTypeOf(const std::filesystem::path& file);

// Hashed files below assets/ are kept for a year; everything else is revalidated.
std::string_view cacheControlOf(const std::filesystem::path& dist, const std::filesystem::path& file);

}
