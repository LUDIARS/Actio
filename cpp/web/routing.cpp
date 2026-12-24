// Domain: web-frontend
#include "routing.hpp"
#include <algorithm>
#include <array>
#include <utility>
#include "actio/numeric.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:b8540ea7 */
#include "contracts/static_path_contract.hpp" /* augur-inject:contract-predicate:32784614 */
#include "contracts/allowed_host_contract.hpp" /* augur-inject:contract-predicate:fa253cb3 */
#include "contracts/proxied_path_contract.hpp" /* augur-inject:contract-predicate:29544d36 */

namespace actio::web {
namespace {
namespace fs = std::filesystem;

bool isIpv4(std::string_view name) {
    int parts = 0;
    for (const auto& part : portus::split(name, '.')) {
        ++parts;
        if (part.empty() || part.size() > 3 || (part.size() > 1 && part.front() == '0')
            || part.find_first_not_of("0123456789") != std::string::npos || actio::requireNumber<int>(part) > 255) return false;
    }
    return parts == 4;
}

// Only bracketed Host values can hold one, so the characters are enough to tell it from a name.
bool isIpv6(std::string_view name) {
    return std::ranges::count(name, ':') >= 2 && name.find_first_not_of("0123456789abcdef:.") == std::string_view::npos;
}

bool isFile(const fs::path& path) {
    std::error_code failed;
    return fs::is_regular_file(path, failed);
}

// Whether every part names an entry below the folder. Windows also reads '\', ':', and device names.
bool isPlainPath(std::string_view path) {
    for (const auto& part : portus::split(path, '/')) {
        if (part == "." || part == "..") return false;
        if (std::ranges::any_of(part, [](unsigned char c) { return c < 0x20 || c == '\\' || c == ':' || c == 0x7f; })) return false;
        if (part.ends_with('.') || part.ends_with(' ')) return false;
        const auto stem = portus::to_lower(part.substr(0, part.find('.')));
        for (const std::string_view device : {"con", "prn", "aux", "nul"}) if (stem == device) return false;
        if (stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && stem[3] >= '0' && stem[3] <= '9') return false;
    }
    return true;
}
}

std::string hostnameOf(std::string_view host) {
    const auto name = portus::to_lower(portus::trim(host));
    if (name.starts_with('[')) return name.substr(1, name.find(']') == std::string::npos ? std::string::npos : name.find(']') - 1);
    const auto colon = name.rfind(':');
    if (colon == std::string::npos || colon + 1 == name.size()
        || name.find_first_not_of("0123456789", colon + 1) != std::string::npos) return name;
    return name.substr(0, colon);
}

bool isAllowedHost(std::string_view host, const std::vector<std::string>& allowed) { return ::augur::invoke_observed(::augur::ContractSpec{"C-90", "d4be3f78", "web/routing.cpp:56"}, actio::contracts::allowed_host_contract, [&]() -> bool { /* augur-inject:contract-wrap:d4be3f78 */
    const auto name = hostnameOf(host);
    if (name.empty()) return false;
    if (name == "localhost" || name.ends_with(".localhost") || isIpv4(name) || isIpv6(name)) return true;
    return std::ranges::any_of(allowed, [&](const std::string& entry) { return portus::to_lower(entry) == name; });
}, host, allowed); /* augur-inject:contract-end:d4be3f78 */ }

bool isProxiedPath(std::string_view path) { return ::augur::invoke_observed(::augur::ContractSpec{"C-91", "f91f41fb", "web/routing.cpp:63"}, actio::contracts::proxied_path_contract, [&]() -> bool { /* augur-inject:contract-wrap:f91f41fb */
    for (const std::string_view prefix : {"/api", "/ws", "/.well-known"}) {
        if (path.starts_with(prefix) && (path.size() == prefix.size() || path[prefix.size()] == '/')) return true;
    }
    return false;
}, path); /* augur-inject:contract-end:f91f41fb */ }

std::optional<StaticResolution> resolveStaticPath(const fs::path& dist, std::string_view path) { return ::augur::invoke_observed(::augur::ContractSpec{"C-89", "d75deef4", "web/routing.cpp:70"}, actio::contracts::static_path_contract, [&]() -> std::optional<StaticResolution> { /* augur-inject:contract-wrap:d75deef4 */
    std::string decoded;
    if (!portus::percent_decode_strict(path, decoded) || !decoded.starts_with('/') || !isPlainPath(decoded)) return std::nullopt;
    const auto start = decoded.find_first_not_of('/');
    const auto relative = start == std::string::npos ? std::string() : decoded.substr(start, decoded.find_last_not_of('/') - start + 1);
    const auto below = [&](const std::string& name) { return dist / fs::path(std::u8string(name.begin(), name.end())); };
    if (!relative.empty()) {
        for (const auto& name : {relative, relative + ".html"}) {
            if (auto file = below(name); isFile(file)) return StaticResolution{std::move(file), false};
        }
        if (auto file = below(relative) / "index.html"; isFile(file)) return StaticResolution{std::move(file), false};
        const auto extension = below(relative).extension();
        if (!extension.empty() && extension != ".html") return std::nullopt;
    }
    auto index = dist / "index.html";
    if (!isFile(index)) return std::nullopt;
    return StaticResolution{std::move(index), !relative.empty()};
}, dist, path); /* augur-inject:contract-end:d75deef4 */ }

std::string_view contentTypeOf(const fs::path& file) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 19> types{{
        {".html", "text/html; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"},
        {".mjs", "text/javascript; charset=utf-8"}, {".css", "text/css; charset=utf-8"},
        {".json", "application/json; charset=utf-8"}, {".webmanifest", "application/manifest+json; charset=utf-8"},
        {".map", "application/json; charset=utf-8"}, {".svg", "image/svg+xml"}, {".png", "image/png"},
        {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".gif", "image/gif"}, {".webp", "image/webp"},
        {".ico", "image/x-icon"}, {".woff", "font/woff"}, {".woff2", "font/woff2"}, {".ttf", "font/ttf"},
        {".txt", "text/plain; charset=utf-8"}, {".wasm", "application/wasm"}}};
    const auto name = file.extension().u8string();
    const auto extension = portus::to_lower(std::string(name.begin(), name.end()));
    for (const auto& [known, type] : types) if (known == extension) return type;
    return "application/octet-stream";
}

std::string_view cacheControlOf(const fs::path& dist, const fs::path& file) {
    const auto relative = file.lexically_relative(dist);
    return !relative.empty() && *relative.begin() == "assets" ? "public, max-age=31536000, immutable" : "no-cache";
}

}
