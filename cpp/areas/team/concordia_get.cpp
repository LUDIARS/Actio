// Domain: team-management
#include "concordia_get.hpp"
#include "portus/util.hpp"

namespace actio::team {
std::optional<portus::FetchResponse> concordiaGet(const Services& services, const std::string& url) {
    portus::FetchRequest request;
    request.headers.emplace_back("Accept", "*/*");
    request.timeout_ms = 10'000;
    try {
        return services.fetch(url, request);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

portus::Json responseJson(const portus::FetchResponse& response) {
    try {
        return portus::utf8_valid(response.body) ? portus::Json::parse(response.body) : portus::Json();
    } catch (const portus::JsonError&) {
        return {};
    }
}
}
