// Domain: web-frontend
#include "config.hpp"
#include <charconv>
#include <stdexcept>
#include "portus/url.hpp"
#include "portus/util.hpp"

namespace actio::web {
namespace {
std::string firstOf(const ReadSetting& read, std::initializer_list<const char*> names, std::string fallback) {
    for (const char* name : names) {
        if (auto value = read(name); !value.empty()) return value;
    }
    return fallback;
}

int portOf(const std::string& text) {
    int port = 0;
    const char* end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, port);
    if (parsed.ec != std::errc{} || parsed.ptr != end || port < 1 || port > 65535)
        throw std::invalid_argument("ACTIO_WEB_PORT must be a port between 1 and 65535");
    return port;
}

void addHosts(std::vector<std::string>& hosts, const std::string& list) {
    for (const auto& part : portus::split(list, ',')) {
        if (const auto host = portus::trim(part); !host.empty()) hosts.push_back(portus::to_lower(host));
    }
}
}

Config loadConfig(const ReadSetting& read, const std::filesystem::path& defaultDist) {
    const bool local = read("ACTIO_LOCAL_MODE") == "1";
    Config config;
    config.host = local ? "127.0.0.1" : "0.0.0.0";
    config.port = portOf(firstOf(read, {"ACTIO_WEB_PORT", "FRONTEND_PORT"}, "5173"));
    const auto dist = read("ACTIO_WEB_DIST_DIR");
    // Excubitor passes UTF-8, which a narrow path would read in the Windows code page.
    config.dist = std::filesystem::absolute(dist.empty() ? defaultDist
        : std::filesystem::path(std::u8string(dist.begin(), dist.end()))).lexically_normal();

    const auto target = firstOf(read, {"ACTIO_URL", "ACTIO_BACKEND_URL"}, "http://" + std::string(local ? "127.0.0.1" : "localhost")
        + ":" + firstOf(read, {"ACTIO_PORT", "BACKEND_PORT"}, "3000"));
    portus::Url backend;
    // The backend shares this machine; a TLS backend was possible in Node but nothing configures one.
    if (!portus::parse_url(target, backend) || backend.scheme != "http")
        throw std::invalid_argument("ACTIO_URL must be an http:// URL of the Actio backend");
    config.backendHost = backend.host;
    config.backendPort = backend.port;
    if (!local) config.backendHostHeader = backend.host_header();

    if (const auto origin = read("ACTIO_CF_PUBLIC_ORIGIN"); !origin.empty()) {
        portus::Url url;
        if (!portus::parse_url(origin, url)) throw std::invalid_argument("ACTIO_CF_PUBLIC_ORIGIN must be a URL");
        config.allowedHosts.push_back(url.host);
    }
    addHosts(config.allowedHosts, read("VITE_ALLOWED_HOSTS"));
    addHosts(config.allowedHosts, read("LUDIARS_ALLOWED_HOSTS"));
    return config;
}

}
