// Domain: planning-support
#pragma once
#include <string>
#include "augur/contract_runtime.hpp"
#include "portus/http_message.hpp"
#include "portus/url.hpp"

namespace actio::contracts {
// Writes carry the configured Pf origin; reads never send one.
inline const auto praeforma_request_headers = augur::post_only(
    [](const portus::HeaderList& result, const std::string& base, const std::string&, const std::string& method) {
        std::string origin;
        for (const auto& [name, value] : result) if (name == "Origin") origin = value;
        portus::Url url;
        return method == "GET" ? origin.empty() : portus::parse_url(base, url) && origin == url.origin();
    });
}
