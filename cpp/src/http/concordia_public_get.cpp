// Domain: external-modules
#include "actio/public_issues.hpp"
#include <algorithm>
#include <chrono>
#include "portus/net.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"

namespace actio {
namespace {
portus::Json getJson(const std::string& url, portus::DbDeadline deadline) {
    using namespace std::chrono;
    const auto remaining = duration_cast<milliseconds>(deadline - steady_clock::now());
    if (remaining.count() <= 0) return {};
    portus::FetchRequest request;
    request.timeout_ms = static_cast<int>(std::min(remaining, milliseconds(5000)).count());
    request.max_response_bytes = 1024 * 1024;
    request.headers.emplace_back("Accept", "application/json");
    try {
        const auto response = portus::fetch(url, request);
        if (!response.ok() || !portus::utf8_valid(response.body)) return {};
        return portus::Json::parse(response.body, 32);
    } catch (const portus::FetchError&) {
        return {};
    } catch (const portus::JsonError&) {
        return {};
    }
}
}

ConcordiaPublicGet makeConcordiaPublicGet(std::string base) {
    const auto separator = base.find("://");
    if (base.size() > 2048 || separator == std::string::npos || base.find_first_of("?#\\") != std::string::npos
        || std::ranges::any_of(base, [](unsigned char byte) { return byte <= 0x20 || byte == 0x7f; })) return {};
    const auto authority = std::string_view(base).substr(separator + 3);
    if (authority.substr(0, authority.find('/')).contains('@')) return {};
    portus::Url url;
    if (!portus::parse_url(base, url) || (url.scheme != "http" && url.scheme != "https")) return {};
    while (base.back() == '/') base.pop_back();
    return [base = std::move(base)](std::string_view path, portus::DbDeadline deadline) {
        return getJson(base + std::string(path), deadline);
    };
}
}
