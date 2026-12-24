// Domain: external-modules
#pragma once
#include <string>
#include "portus/url.hpp"

namespace actio::plansupport {
// Only an operator-configured http(s) address without credentials, query or fragment is contacted.
bool validServiceUrl(const std::string& text, portus::Url& url);
// base.replace(/\/$/, "")
std::string withoutTrailingSlash(std::string base);
}
