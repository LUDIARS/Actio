// Domain: team-management
#include "service_post.hpp"
#include <stdexcept>

namespace actio::team {
void postToService(const Services& services, const std::string& url, const portus::Json& body,
                   const std::string& service) {
    portus::FetchRequest request;
    request.method = "POST";
    request.headers.emplace_back("Content-Type", "application/json");
    request.headers.emplace_back("Accept", "*/*");
    request.body = body.dump();
    request.timeout_ms = 10'000;
    // Accepted is accepted, even when the rest of the answer is lost. Sending again would deliver it twice.
    request.ignore_body = true;
    int status = 0;
    try {
        status = services.fetch(url, request).status;
    } catch (const portus::FetchCancelled&) {
        throw;
    } catch (const std::exception&) {
        throw std::runtime_error(service + " is unreachable");
    }
    if (status < 200 || status > 299) throw std::runtime_error(service + " returned HTTP " + std::to_string(status));
}
}
