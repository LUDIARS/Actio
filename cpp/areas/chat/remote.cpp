// Domain: external-modules
#include "remote.hpp"
#include "portus/url.hpp"

#include <stdexcept>

namespace actio::chat {
portus::FetchResponse send(const Remote& remote, const std::string& url, const RemoteRequest& request) {
    portus::FetchRequest outgoing;
    outgoing.method = request.method;
    outgoing.headers = {{"accept", "*/*"}, {"authorization", request.scheme + ' ' + request.bearer},
                        {"content-type", request.contentType}};
    outgoing.body = request.body.value_or("");
    outgoing.timeout_ms = request.timeoutMs;
    outgoing.cancel = remote.cancel;
    try {
        return remote.fetch(url, outgoing);
    } catch (const portus::FetchCancelled&) {
        throw std::runtime_error("This operation was aborted");
    } catch (const portus::FetchError& error) {
        throw std::runtime_error(std::string_view(error.what()) == "timeout"
            ? "The operation was aborted due to timeout" : "fetch failed");
    }
}

bool serviceAddress(const std::string& address) {
    portus::Url url;
    return portus::parse_url(address, url) && (url.scheme == "http" || url.scheme == "https") && url.userinfo.empty()
        && address.find_first_of("?#") == std::string::npos;
}

std::string withoutSlash(std::string address) {
    if (address.ends_with('/')) address.pop_back();
    return address;
}

std::string requiredSetting(const Services& services, const std::string& key) {
    auto value = services.setting(key);
    if (value.empty()) throw std::runtime_error("[secrets] Required secret \"" + key + "\" is not set");
    return value;
}
}
