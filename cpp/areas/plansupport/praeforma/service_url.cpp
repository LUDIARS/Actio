// Domain: planning-support
#include "service_url.hpp"

namespace actio::plansupport {
bool validServiceUrl(const std::string& text, portus::Url& url) {
    return portus::parse_url(text, url) && (url.scheme == "http" || url.scheme == "https") && url.userinfo.empty()
        && text.find_first_of("?#") == std::string::npos;
}

std::string withoutTrailingSlash(std::string base) {
    if (base.ends_with('/')) base.pop_back();
    return base;
}
}
