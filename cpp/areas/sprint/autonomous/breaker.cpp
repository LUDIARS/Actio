#include "breaker.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"

namespace actio::sprint {
Breaker interpretBreakerStatus(std::optional<int> status) {
    if (status == 200) return Breaker::Allowed;
    return status == 409 ? Breaker::Open : Breaker::Unavailable;
}

std::string_view breakerName(Breaker verdict) {
    switch (verdict) {
    case Breaker::Allowed: return "allowed";
    case Breaker::Open: return "open";
    case Breaker::Unavailable: break;
    }
    return "unavailable";
}

Breaker checkSprintBreaker(Call& call, portus::FetchCancelFlag cancel) {
    call.releaseDb();
    const auto endpoint = call.services.setting("CONCORDIA_URL");
    portus::Url url;
    if (!portus::parse_url(std::string(portus::trim(endpoint)), url) || (url.scheme != "http" && url.scheme != "https")
        || !url.userinfo.empty())
        return interpretBreakerStatus(std::nullopt);
    portus::FetchRequest request;
    request.method = "POST";
    request.headers = {{"Content-Type", "application/json"}, {"Accept", "*/*"}};
    request.body = R"({"source":"actio_sprint"})";
    request.timeout_ms = 5000;
    request.cancel = std::move(cancel);
    try {
        // The path is absolute, so a path inside CONCORDIA_URL is dropped, as `new URL(path, base)` does.
        return interpretBreakerStatus(
            call.services.fetch(url.origin() + "/v1/autonomous-loop/circuit-breaker/check", request).status);
    } catch (const portus::FetchCancelled&) {
        throw;  // The caller or the process stopped, which says nothing about the breaker.
    } catch (const portus::FetchError&) {
        // The caller records that the check was unavailable.
        return interpretBreakerStatus(std::nullopt);
    }
}
}
